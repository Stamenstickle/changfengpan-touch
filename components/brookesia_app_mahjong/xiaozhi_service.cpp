#include "xiaozhi_service.hpp"
#include "mahjong_services.hpp"
#include "voice_followup.h"
#include "esp_xiaozhi_chat.h"
#include "esp_xiaozhi_info.h"
#include "esp_mcp_tool.h"
#include "esp_mcp_property.h"
#include "mahjong_score.h"
#include "mahjong_spoken_limit.h"
#include "esp_opus_enc.h"
#include "esp_opus_dec.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <atomic>
#include <mutex>
#include <cstdarg>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace xiaozhi {
namespace {
std::mutex mutex;
Status snapshot{State::OFF,"连接后即可语音结算"};
std::atomic<bool> wanted{false},record_requested{false},stop_requested{false},speech_done{false},transport_failed{false};
std::atomic<bool> connected{false};
std::atomic<bool> continuous{false},utterance_received{false};
std::atomic<bool> tts_started{false},server_closed{false};
std::atomic<int> recognized_limit{0};
std::atomic<uint32_t> reply_activity_ms{0};
esp_xiaozhi_chat_handle_t chat=0;
bool started=false,audio_open=false,listening=false;
// esp_audio_codec recommends ~40 KiB for encoders (README.md, performance notes).
// Keep room for our protocol calls while preserving stack overflow detection.
constexpr uint32_t VOICE_STACK_BYTES=48*1024;
int mahjong_id=-1,xiaozhi_id=-1;
struct Packet {size_t size;uint8_t data[2048];};
QueueHandle_t audio_queue=nullptr;
void *encoder=nullptr,*decoder=nullptr;
int64_t listening_since=0,reply_since=0;
uint32_t clock_ms() {return static_cast<uint32_t>(esp_timer_get_time()/1000);}
void connection_probe(const char *stage,esp_err_t result=ESP_OK)
{
    ESP_LOGI("xiaozhi_app","Connection %s: %s; internal free/largest: %u/%u; PSRAM free/largest: %u/%u",
             stage,esp_err_to_name(result),(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
void status_set(State s,const std::string &message) {std::lock_guard<std::mutex> lock(mutex);snapshot={s,message};}
void drain()
{
    Packet *p;
    while(xQueueReceive(audio_queue,&p,0)==pdTRUE) free(p);
}
esp_err_t get_state_tool(const esp_mcp_property_list_t *,esp_mcp_tool_result_t *result)
{
    std::string text = "\u56fa\u5b9a\u73a9\u5bb6\u7f16\u53f7\uff1aP1=\u4e00\u53f7\u73a9\u5bb6\uff0cP2=\u4e8c\u53f7\u73a9\u5bb6\uff0cP3=\u4e09\u53f7\u73a9\u5bb6\uff0cP4=\u56db\u53f7\u73a9\u5bb6\uff1b\u7f16\u53f7\u4e0d\u968f\u5e84\u5bb6\u6216\u81ea\u98ce\u53d8\u5316\u3002 ";
    text += mahjong::scoreboard_status();
    return esp_mcp_tool_result_add_text(result,text.c_str());
}
bool is_tsumo_command(const char *command)
{
    if(!command) return false;
    while(*command==' ' || *command=='\t' || *command=='\r' || *command=='\n') ++command;
    static constexpr char verb[]="TSUMO";
    for(size_t i=0;i<sizeof(verb)-1;i++) {
        char c=command[i];
        if(c>='a' && c<='z') c=static_cast<char>(c-'a'+'A');
        if(c!=verb[i]) return false;
    }
    const char next=command[sizeof(verb)-1];
    return next==' ' || next=='\t' || next=='\r' || next=='\n' || next=='\0';
}
void append_format(char *buffer,size_t capacity,size_t *used,const char *format,...)
{
    if(!buffer || !used || !format || *used>=capacity) return;
    va_list args;
    va_start(args,format);
    const size_t remaining=capacity-*used;
    const int written=vsnprintf(buffer+*used,remaining,format,args);
    va_end(args);
    if(written<0) return;
    *used+=(static_cast<size_t>(written)<remaining)?
        static_cast<size_t>(written):remaining-1;
}
esp_err_t calculate_score_tool(const esp_mcp_property_list_t *properties,
                               esp_mcp_tool_result_t *result)
{
    const int han=esp_mcp_property_list_get_property_int(properties,"han");
    const int fu=esp_mcp_property_list_get_property_int(properties,"fu");
    const int yakuman_multiplier=esp_mcp_property_list_get_property_int(
        properties,"yakuman_multiplier");
    const bool dealer=esp_mcp_property_list_get_property_bool(properties,"winner_is_dealer");
    const char *win_type=esp_mcp_property_list_get_property_string(properties,"win_type");
    const bool want_ron=win_type && (!strcmp(win_type,"ron") || !strcmp(win_type,"both"));
    const bool want_tsumo=win_type && (!strcmp(win_type,"tsumo") || !strcmp(win_type,"both"));
    if(!want_ron && !want_tsumo) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"win_type 必须是 ron、tsumo 或 both；信息不足时选 both。\nwin_type must be ron, tsumo, or both; use both when unspecified.");
    }

    mahjong_score_t score{};
    const bool score_valid=yakuman_multiplier>0 ?
        (yakuman_multiplier<=6 && han==13 && fu==30 &&
         mahjong_score_calculate_yakuman(yakuman_multiplier,dealer,&score)) :
        (yakuman_multiplier==0 &&
         mahjong_score_calculate(han,fu,dealer,&score));
    if(!score_valid) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"番数、符数或役满倍数无效。普通番符按最终番数和进位符数输入；明确报二至六倍役满时填han=13、fu=30及yakuman_multiplier=2至6。\nInvalid score input. Named double-to-sextuple yakuman requires han=13, fu=30, and yakuman_multiplier=2..6.");
    }
    if(want_ron && !want_tsumo && !score.ron_valid) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"20符通常只适用于平和自摸；荣和请核实符数，平和荣和通常为30符。\n20 fu is normally pinfu tsumo only; verify ron fu (pinfu ron is normally 30 fu).");
    }

    char text[768]{};
    size_t used=0;
    if(yakuman_multiplier>0) {
        append_format(text,sizeof(text),&used,"日麻点数计算：%d倍役满，%s家；底分%d。结果不含本场和立直棒。\nRiichi score: %d× yakuman, %s dealer; basic points %d. Honba and riichi sticks are excluded.",
            yakuman_multiplier,dealer?"庄":"闲",(int)score.base_points,
            yakuman_multiplier,dealer?"":"non-",(int)score.base_points);
    } else {
        append_format(text,sizeof(text),&used,"日麻点数计算：%d番%d符，%s家；底分%d。结果不含本场和立直棒。\nRiichi score: %d han, %d fu, %s dealer; basic points %d. Honba and riichi sticks are excluded.",
            han,fu,dealer?"庄":"闲",(int)score.base_points,han,fu,dealer?"":"non-",(int)score.base_points);
    }
    if(want_ron) {
        if(score.ron_valid) {
            append_format(text,sizeof(text),&used,"\n荣和：%d点。\nRon: %d points.",(int)score.ron_points,(int)score.ron_points);
        } else {
            append_format(text,sizeof(text),&used,"\n20符不成立荣和点数（通常是平和自摸）；请核实符数。\n20 fu has no ron value (normally pinfu tsumo); verify the fu.");
        }
    }
    if(want_tsumo) {
        if(dealer) {
            append_format(text,sizeof(text),&used,"\n自摸：其他三家各付%d点，合计%d点。\nTsumo: each of the three opponents pays %d, total %d.",
                (int)score.nondealer_tsumo_payment,(int)score.tsumo_total,(int)score.nondealer_tsumo_payment,(int)score.tsumo_total);
        } else {
            append_format(text,sizeof(text),&used,"\n自摸：庄家付%d点，另两家各付%d点，合计%d点。\nTsumo: the dealer pays %d; each other player pays %d; total %d.",
                (int)score.dealer_tsumo_payment,(int)score.nondealer_tsumo_payment,(int)score.tsumo_total,
                (int)score.dealer_tsumo_payment,(int)score.nondealer_tsumo_payment,(int)score.tsumo_total);
        }
    }
    if(yakuman_multiplier>0) {
        append_format(text,sizeof(text),&used,"\n已按明确指定的%d倍役满计分。\nApplied the explicitly requested %d× yakuman.",
            yakuman_multiplier,yakuman_multiplier);
    } else if(han>=13) {
        append_format(text,sizeof(text),&used,"\n13番及以上累计役满按单倍役满计算；明确报出的二至六倍役满需另填倍数。\n13+ counted han is one yakuman; explicitly named 2×–6× yakuman requires its multiplier.");
    }
    return esp_mcp_tool_result_add_text(result,text);
}
esp_err_t rules_reference_tool(const esp_mcp_property_list_t *,
                               esp_mcp_tool_result_t *result)
{
    static const char reference[]=
        "日麻基础规则参考（常见日本立直规则；雀庄设定优先，供托另计）：\n"
        "1. 和牌至少要有一个成立役。宝牌、赤宝牌和里宝牌只加番，不是役；无役时不能只靠宝牌和牌。立直、门前清自摸和、平和、七对子等要求门清；副露可能降低一气通贯、三色同顺、混一色、纯全带幺九的番数。\n"
        "2. 常见1番役：立直、一发、门清自摸、平和、断幺九、门清一杯口、海底/河底、岭上/抢杠；场风/自风/三元牌刻子通常每组1番，双风刻子通常合计2番。常见2番役：七对子、对对和、三暗刻、小三元、混老头；门清三色同顺/一气通贯/混全带幺九通常2番，副露后通常减1番；混一色门清3番、副露2番。断幺九开放时是否成立依规则。番数仍须按完整牌型核实。\n"
        "3. 符以20符底符起算：门清荣和加10符，普通自摸加2符（平和自摸例外）；坎张、边张、单骑待各加2符。中张明刻2/暗刻4符，幺九字牌明刻4/暗刻8符；杠子按对应刻子的4倍计。非役牌雀头0符，役牌雀头每种通常加2符，双风雀头常见计4符（雀庄可能不同）。总符向上进位到10符；七对子固定25符；平和自摸固定20符且至少2番。不能二次进位。\n"
        "4. 底分通常为符×2^(番+2)。口述档位映射：满贯=5番、跳满=6番、倍满=8番、三倍满=11番、役满=13番；限役档用30符作为计分器输入，不再追问符数。满贯底分2000：5番以上，或4番40符以上，或3番70符以上；未到门槛时不能直接报满贯。例：庄家3番50符底分1600，荣和9600点，自摸其他三家各付3200点，绝不是8000点。跳满6–7番底分3000，倍满8–10番4000，三倍满11–12番6000，13番以上累计役满默认按单倍8000底分。明确说二倍、三倍、四倍、五倍或六倍役满时必须指定对应倍数2–6，底分分别为16000、24000、32000、40000、48000；这与累计番数13番以上不同。\n"
        "Voice-tier rule: baiman is 8-10 han/base 4000; sanbaiman is 11-12/base 6000. Preserve leading san (\u4e09) in sanbaiman; do not downgrade it to baiman. If unclear in the recognized words, clarify.\n"
        "5. 荣和或自摸遇到满贯、跳满、倍满、三倍满、役满时都必须调用计分器，不能口算。荣和由放铳者直接支付计分器给出的整笔点数，不拆分。荣和：庄家付底分×6、闲家付×4。自摸才由三家分摊：庄家自摸三家各付×2；闲家自摸由庄家付×2、另两家各付×1。每笔支付分别向上进位到100点。\n"
        "5a. 自摸番符速查（每格A/B：庄家和牌时三家各付A；闲家和牌时庄家付A、另两家各付B）：符20 25 30 40 50 60 70 80 90 100 110。1番：30=500/300，40=700/400，50=800/400，60=1000/500，70=1200/600，80=1300/700，90=1500/800，100=1600/800，110=1800/900。2番：20=700/400，25=800/400，30=1000/500，40=1300/700，50=1600/800，60=2000/1000，70=2300/1200，80=2600/1300，90=2900/1500，100=3200/1600，110=3600/1800。3番：20=1300/700，25=1600/800，30=2000/1000，40=2600/1300，50=3200/1600，60=3900/2000，70符及以上=4000/2000（满贯）。4番：20=2600/1300，25=3200/1600，30=3900/2000，40符及以上=4000/2000（满贯）。5番满贯=4000/2000；6–7番跳满=6000/3000；8–10番倍满=8000/4000；11–12番三倍满=12000/6000；13番以上累计役满默认按单倍=16000/8000。明确报二至六倍役满时，庄闲自摸的每家基本支付均在单倍役满表上乘以2至6；荣和仍由放铳者支付完整总额，不拆分。每格不含本场；供托另归和牌者。表中数字与设备计分器一致，点数问题仍调用 calculate_score，不靠记忆估算。\n"
        "6. 每本场荣和另加300点由放铳者支付；自摸每家另付100点。每根立直棒为1000点归和牌者。本场和立直棒不包含在基本点数表中。\n"
        "7. 点数工具只接受已确认的总番、已进位符数、庄闲和荣和/自摸，不识别牌面、不推断役/符，也不验证和牌是否合法。凡番符或满贯档位的荣胡/自摸点数问题都必须调用 self.mahjong.calculate_score；荣胡由放铳者支付完整结果，自摸才逐家分摊。满贯/跳满/倍满/三倍满/役满分别输入5/6/8/11/13番，档位问题用30符，不再追问符数；明确的二至六倍役满额外设置yakuman_multiplier=2..6、han=13、fu=30。累计13番以上仍默认为单倍役满，不能把累计番数当役满倍数。信息不足只追问其他缺项，不要心算。\n"
        "8. 本记分器局数编号固定：0-3东一至东四，4-7南一至南四，8-11西一至西四；12表示终局。西三局必须设为 index 10（SET ROUND 10），南三局才是 index 6（SET ROUND 6）。用户要求改局数、本场或供托时，必须调用 preview_settlement 生成设置预览：局数用 SET ROUND 0-11（东一=0、南一=4、西一=8），本场用 SET HONBA 0-99，供托棒数用 SET STICKS 0-99（也接受 SET RIICHI）；不要把这些要求当作点数结算或只口头回答。\n"
        "\nRiichi reference (common Japanese rules; the table's house rules take precedence; honba/sticks are separate):\n"
        "1. A winning hand needs a valid yaku. Dora, aka-dora and ura-dora add han but are not yaku. Menzen-only yaku include riichi, menzen tsumo, pinfu and chiitoitsu; calls can reduce the value of some yaku.\n"
        "2. Common 1-han yaku include riichi, ippatsu, menzen tsumo, pinfu, tanyao, menzen iipeikou, haitei/houtei, rinshan and chankan. Seat/round wind and dragon triplets are usually 1 han each; a double-wind triplet is commonly 2 han. Chiitoitsu, toitoi, sanankou and shousangen are commonly 2 han. Sanshoku doujun, ittsuu and chanta are generally 2 han closed/1 open; honitsu is 3 closed/2 open. Open tanyao is a house-rule variation. Check the full hand before assigning yaku.\n"
        "3. Start with 20 fu: add 10 for closed ron; add 2 for tsumo except pinfu tsumo. Kanchan, penchan and tanki waits add 2. A simple open/concealed triplet is 2/4 fu; terminal/honor triplet is 4/8; a kan is four times the matching triplet. A non-value pair is 0; each value-honor pair usually adds 2, with a double-wind pair commonly 4 (some tables use 2). Round the total up to ten. Chiitoitsu is fixed 25 fu; pinfu tsumo is fixed 20 fu and needs at least two han. Do not round 25 fu or an already rounded value again.\n"
        "4. Basic points are normally fu × 2^(han+2). Spoken limits map exactly: mangan=5 han, haneman=6, baiman=8, sanbaiman=11, yakuman=13; use 30 fu as calculator input for a named limit and do not ask for fu. Mangan is 2000 basic points at 5+ han, 4 han 40+ fu, or 3 han 70+ fu. Below those thresholds do not call it mangan. Example: dealer 3 han 50 fu has 1600 basic points, 9600 ron, or 3200 from each opponent on tsumo—not 8000. Haneman 6–7 han=3000; baiman 8–10=4000; sanbaiman 11–12=6000; counted yakuman 13+=8000. For explicitly named double/triple/quadruple/quintuple/sextuple yakuman, bases are 16000/24000/32000/40000/48000; multiply every single-yakuman payment by that count. This is separate from counted han.\n"
        "Voice tiers: baiman is 8-10 han/base 4000; sanbaiman is 11-12/base 6000. Preserve the leading san (\u4e09) in sanbaiman; never collapse it to baiman. If speech is ambiguous, clarify instead of downgrading.\n"
        "5. Ron is paid as one complete score by the discarder; never split ron among players. It is 6× basic points for a dealer and 4× for a non-dealer. Only tsumo is paid by all opponents: dealer tsumo is 2× from each opponent; non-dealer tsumo is 2× from the dealer and 1× from each other player. Round each payment up to 100 separately.\n"
        "5a. Tsumo han/fu lookup (each cell A/B: when the winner is dealer, all three opponents pay A; when the winner is non-dealer, the dealer pays A and each other child pays B): fu 20 25 30 40 50 60 70 80 90 100 110. 1 han: 30=500/300, 40=700/400, 50=800/400, 60=1000/500, 70=1200/600, 80=1300/700, 90=1500/800, 100=1600/800, 110=1800/900. 2 han: 20=700/400, 25=800/400, 30=1000/500, 40=1300/700, 50=1600/800, 60=2000/1000, 70=2300/1200, 80=2600/1300, 90=2900/1500, 100=3200/1600, 110=3600/1800. 3 han: 20=1300/700, 25=1600/800, 30=2000/1000, 40=2600/1300, 50=3200/1600, 60=3900/2000, 70 fu or more=4000/2000 (mangan). 4 han: 20=2600/1300, 25=3200/1600, 30=3900/2000, 40 fu or more=4000/2000 (mangan). 5 han mangan=4000/2000; 6–7 han haneman=6000/3000; 8–10 han baiman=8000/4000; 11–12 han sanbaiman=12000/6000; 13+ han counted yakuman=16000/8000. These are basic tsumo payments, excluding honba; riichi sticks go to the winner. Values match the device calculator. Still call calculate_score for point questions; never estimate from memory.\n"
        "6. Each honba adds 300 to ron or 100 from each opponent on tsumo; each riichi stick is 1000 to the winner. These are excluded from the basic score.\n"
        "7. The calculator requires confirmed total han, rounded fu, dealer status and ron/tsumo. It cannot inspect tiles or determine yaku/fu/hand legality. For any ron/tsumo point question involving han/fu or a named limit, call self.mahjong.calculate_score; ron is paid in full by the discarder and is never split, while only tsumo is split. Named limits use mangan/haneman/baiman/sanbaiman/yakuman = 5/6/8/11/13 han with 30 fu. Ask only for other missing inputs and never do arithmetic from memory. For explicitly named 2x-6x yakuman set yakuman_multiplier=2..6, han=13 and fu=30; counted 13+ han remains one yakuman by default.\n"
        "8. Round indices are fixed: 0-3 East 1-4, 4-7 South 1-4, 8-11 West 1-4; 12 means match ended. West 3 is index 10 (SET ROUND 10), while South 3 is index 6 (SET ROUND 6). After South 4, West round starts only if the top score is below 30,000. In West, the match ends after the dealer passes once someone reaches 30,000, or after West 4. To change multiple state values in one utterance, submit one atomic preview_settlement command: SET STATE ROUND <index> HONBA <count> [STICKS <count>]. Example: ?set East 3 and one honba? maps exactly to SET STATE ROUND 2 HONBA 1; East 3 is index 2, not South 1/index 4. Do not split changes into multiple tool calls because only one pending preview is allowed. A single field may use SET ROUND 0..11, SET HONBA 0..99, or SET STICKS 0..99 (SET RIICHI is an alias); these are state-setting previews, not score settlements.";
    return esp_mcp_tool_result_add_text(result,reference);
}
esp_err_t preview_tool(const esp_mcp_property_list_t *properties,esp_mcp_tool_result_t *result)
{
    const char *command=esp_mcp_property_list_get_property_string(properties,"command");
    if(is_tsumo_command(command)) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,
            "\u81ea\u6478\u4e0d\u80fd\u901a\u8fc7\u901a\u7528\u7ed3\u7b97\u547d\u4ee4\u63d0\u4ea4\u3002\u62a5\u756a\u7b26\u6216\u6ee1\u8d2f\u6863\u4f4d\u65f6\u8c03\u7528 preview_tsumo_score\uff1b\u76f4\u63a5\u62a5\u81ea\u6478\u70b9\u6570\u65f6\u8c03\u7528 preview_tsumo_total\uff0c\u6309\u5e84\u5bb6 1/2\u3001\u4e24\u5bb6\u95f2\u5bb6\u5404 1/4 \u5206\u644a\u5e76\u9010\u5bb6\u5411\u4e0a\u8fdb\u4f4d\u5230100\u3002\u8363\u80e1\u4e0d\u62c6\u5206\uff0c\u653e\u94f3\u8005\u76f4\u63a5\u652f\u4ed8\u8ba1\u5206\u5668\u7ed9\u51fa\u7684\u5168\u989d\u3002\u5206\u6570\u672a\u6539\u53d8\u3002\n"
            "Do not submit tsumo through the generic settlement command. Use preview_tsumo_score for han/fu or a named limit. Use preview_tsumo_total for directly stated tsumo points and split 2:1:1 with each share rounded up to 100. Never split ron; the discarder pays the complete calculator score. No score was changed.");
    }
    if(!wanted || !mahjong::tool_submit(command)) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"指令无效或已有待确认预览，分数未改变。已有预览时只提示看屏幕，不要再次要求口头确认或重复提交；参数无效时只追问缺失的那一项。");
    }
    return esp_mcp_tool_result_add_text(result,"预览已生成，尚未记分。只需简短说：预览好了，请看场风盘。不要复述整条指令，不要问是不是、对不对、请确认；唯一记分确认在触屏上完成。");
}
esp_err_t preview_ron_tool(const esp_mcp_property_list_t *properties,
                           esp_mcp_tool_result_t *result)
{
    const int winner=esp_mcp_property_list_get_property_int(properties,"winner");
    const int discarder=esp_mcp_property_list_get_property_int(properties,"discarder");
    const char *model_limit=esp_mcp_property_list_get_property_string(properties,"limit");
    const char *spoken_limit=mahjong_spoken_limit_token(recognized_limit.load());
    // A clear named tier in this utterance takes precedence over an LLM's
    // substituted token or numeric amount. Never infer a missing spoken word.
    const char *limit=spoken_limit[0]?spoken_limit:model_limit;
    ESP_LOGI("xiaozhi_app","Ron tool args: winner=P%d discarder=P%d limit=%s",
        winner,discarder,(limit && limit[0])?limit:"none");
    if(limit && limit[0]) {
        bool winner_is_dealer=false;
        int han=0;
        int32_t points=0;
        uint8_t dealer_player=0;
        const int multiplier=mahjong_score_named_yakuman_multiplier(limit);
        if(winner<1 || winner>4 || discarder<1 || discarder>4 || winner==discarder ||
           !wanted || !mahjong::tool_submit_ron_named_limit(
               (uint8_t)winner,(uint8_t)discarder,limit,&winner_is_dealer,
               &han,&points,&dealer_player)) {
            esp_mcp_tool_result_set_is_error(result,true);
            return esp_mcp_tool_result_add_text(result,
                "限役荣和预览未生成：请使用 mangan、haneman、baiman、sanbaiman 或 yakuman；和牌者与放铳者须为不同的P1至P4。已有预览时先查看屏幕。分数未改变。英文名称 must be one of mangan, haneman, baiman, sanbaiman, yakuman.");
        }
        char message[256];
        std::snprintf(message,sizeof(message),
            "P%d%s（当前庄家P%d）按%s（%d番%s）荣和%d点：P%d放铳，P%d和牌。已生成未记分预览，请在触屏核对。",
            winner,winner_is_dealer?"（庄家）":"（闲家）",dealer_player,
            limit,han,multiplier>1?"倍役满":"30符", 
            (int)points,discarder,winner);
        return esp_mcp_tool_result_add_text(result,message);
    }
    const int points=esp_mcp_property_list_get_property_int(properties,"points");
    const int han=esp_mcp_property_list_get_property_int(properties,"han");
    const int fu=esp_mcp_property_list_get_property_int(properties,"fu");
    const int multiplier=esp_mcp_property_list_get_property_int(properties,"yakuman_multiplier");
    if(han!=0 || fu!=0 || multiplier!=0) {
        bool winner_is_dealer=false;
        int32_t calculated_points=0;
        uint8_t dealer_player=0;
        if(winner<1 || winner>4 || discarder<1 || discarder>4 ||
           points!=0 || !wanted || !mahjong::tool_submit_ron_score(
                (uint8_t)winner,(uint8_t)discarder,han,fu,multiplier,
                &winner_is_dealer,&calculated_points,&dealer_player)) {
            esp_mcp_tool_result_set_is_error(result,true);
            return esp_mcp_tool_result_add_text(result,
                "荣和番符预览未生成：只传明确点数points，或总番han和已进位符fu，两种方式不要混用。倍役满用han=13、fu=30、yakuman_multiplier=1..6。已有预览时先查看屏幕，分数未改变。");
        }
        char message[224];
        std::snprintf(message,sizeof(message),
            "P%d%s荣和P%d，荣和点数%d，当前庄家P%d。预览已生成，尚未记分；请看场风盘，不再要求口头确认。",
            winner,winner_is_dealer?"（庄家）":"（闲家）",discarder,
            (int)calculated_points,dealer_player);
        return esp_mcp_tool_result_add_text(result,message);
    }
    if(winner<1 || winner>4 || discarder<1 || discarder>4 || winner==discarder ||
       points<100 || points>288000 || points%100!=0) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"荣和参数无效：和牌者与放铳者须为不同的P1至P4，点数须为100的倍数。分数未改变；只追问无效或缺少的字段。");
    }

    char command[48];
    snprintf(command,sizeof(command),"RON P%d P%d %d",winner,discarder,points);
    if(!wanted || !mahjong::tool_submit(command)) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"荣和预览未提交或已有待确认预览，分数未改变。已有预览时提示查看场风盘，不要重复提交或要求口头确认。");
    }
    return esp_mcp_tool_result_add_text(result,"荣和预览已生成，尚未记分。只需简短提示查看场风盘；不要复述整条指令或要求口头确认，唯一记分确认在触屏完成。");
}
esp_err_t preview_transfer_tool(const esp_mcp_property_list_t *properties,
                                esp_mcp_tool_result_t *result)
{
    const int payer=esp_mcp_property_list_get_property_int(properties,"payer");
    const int receiver=esp_mcp_property_list_get_property_int(properties,"receiver");
    const int points=esp_mcp_property_list_get_property_int(properties,"points");
    if(payer<1 || payer>4 || receiver<1 || receiver>4 || payer==receiver ||
       points<100 || points>99900 || points%100!=0) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"荣和参数无效：付款者与和牌者须为不同的P1至P4，点数须为100的倍数。分数未改变；只追问无效或缺少的字段。");
    }

    char command[48];
    snprintf(command,sizeof(command),"RON P%d P%d %d",receiver,payer,points);
    if(!wanted || !mahjong::tool_submit(command)) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"荣和预览未提交或已有待确认预览，分数未改变。已有预览时提示查看场风盘，不要重复提交或要求口头确认。");
    }
    return esp_mcp_tool_result_add_text(result,"荣和结算预览已生成，尚未记分。只需简短提示查看场风盘；放铳者扣点、和牌者得点，并按庄家是否和牌更新庄位和本场，最终须在触屏确认。");
}
esp_err_t preview_tsumo_score_tool(const esp_mcp_property_list_t *properties,
                                   esp_mcp_tool_result_t *result)
{
    const int winner=esp_mcp_property_list_get_property_int(properties,"winner");
    const char *model_limit=esp_mcp_property_list_get_property_string(properties,"limit");
    const char *spoken_limit=mahjong_spoken_limit_token(recognized_limit.load());
    const char *limit=spoken_limit[0]?spoken_limit:model_limit;
    if(limit && limit[0]) {
        bool winner_is_dealer=false;
        int han=0;
        int32_t total=0,dealer_payment=0,other_payment=0;
        uint8_t dealer_player=0;
        const int multiplier=mahjong_score_named_yakuman_multiplier(limit);
        if(winner<1 || winner>4 || !wanted ||
           !mahjong::tool_submit_tsumo_named_limit((uint8_t)winner,limit,
               &winner_is_dealer,&han,&total,&dealer_payment,&other_payment,
               &dealer_player)) {
            esp_mcp_tool_result_set_is_error(result,true);
            return esp_mcp_tool_result_add_text(result,
                "限役自摸预览未生成：limit须为mangan、haneman、baiman、sanbaiman、yakuman或明确的double至sextuple_yakuman；winner须为P1至P4。已有预览时先查看屏幕，分数未改变。英文: use the exact named limit token.");
        }
        char message[384];
        if(winner_is_dealer) {
            std::snprintf(message,sizeof(message),
                "P%d当前为庄家（庄位P%d），按%s（%d番%s）自摸预览：其余三家各付%d点，合计%d点；尚未记分，请在触屏核对。",
                winner,dealer_player,limit,han,multiplier>1?"倍役满":"30符",
                (int)other_payment,(int)total);
        } else {
            std::snprintf(message,sizeof(message),
                "P%d当前为闲家（庄位P%d），按%s（%d番%s）自摸预览：庄家付%d点，另两家各付%d点，合计%d点；尚未记分，请在触屏核对。",
                winner,dealer_player,limit,han,multiplier>1?"倍役满":"30符",
                (int)dealer_payment,(int)other_payment,(int)total);
        }
        return esp_mcp_tool_result_add_text(result,message);
    }
    const int han=esp_mcp_property_list_get_property_int(properties,"han");
    const int fu=esp_mcp_property_list_get_property_int(properties,"fu");
    const int yakuman_multiplier=esp_mcp_property_list_get_property_int(
        properties,"yakuman_multiplier");
    bool winner_is_dealer=false;
    int32_t total=0,dealer_payment=0,other_payment=0;
    uint8_t dealer_player=0;
    if(winner<1 || winner>4 || han<1 || han>99 || fu<20 || fu>110 ||
       yakuman_multiplier<0 || yakuman_multiplier>6 ||
       !mahjong::tool_submit_tsumo_score((uint8_t)winner,han,fu,
           yakuman_multiplier,
           &winner_is_dealer,&total,&dealer_payment,&other_payment,&dealer_player)) {
        esp_mcp_tool_result_set_is_error(result,true);
        if(han<1 || han>99 || fu<20 || fu>110)
            return esp_mcp_tool_result_add_text(result,"自摸参数无效或不完整。此工具只接受 winner、最终总番 han、已进位符 fu。分数未改变。");
        return esp_mcp_tool_result_add_text(result,"玩家编号无效、点数无法计算，或已有待确认预览。分数未改变；若已有预览，请先查看并在触屏处理。");
    }

    char message[384]{};
    if(yakuman_multiplier>0 && winner_is_dealer) {
        std::snprintf(message,sizeof(message),
            "\u56fa\u5b9a\u7f16\u53f7 P%d\uff08\u5f53\u524d\u5e84\u5bb6\uff09\u81ea\u6478\uff0c\u6309%d\u500d\u5f79\u6ee1\u751f\u6210\u9884\u89c8\uff1a\u53e6\u5916\u4e09\u5bb6\u5404\u4ed8%d\u70b9\uff0c\u5408\u8ba1%d\u70b9\uff1b\u4e0d\u542b\u672c\u573a\u548c\u4f9b\u6258\u3002\u8bf7\u6838\u5bf9\u5c4f\u5e55\u540e\u89e6\u5c4f\u786e\u8ba4\u3002",
            winner,yakuman_multiplier,(int)other_payment,(int)total);
    } else if(yakuman_multiplier>0) {
        std::snprintf(message,sizeof(message),
            "\u56fa\u5b9a\u7f16\u53f7 P%d\u81ea\u6478\uff08\u5f53\u524d\u5e84\u5bb6\u4e3aP%d\uff09\uff0c\u6309%d\u500d\u5f79\u6ee1\u751f\u6210\u9884\u89c8\uff1a\u5e84\u5bb6\u4ed8%d\u70b9\uff0c\u53e6\u5916\u4e24\u5bb6\u5404\u4ed8%d\u70b9\uff0c\u5408\u8ba1%d\u70b9\uff1b\u4e0d\u542b\u672c\u573a\u548c\u4f9b\u6258\u3002\u8bf7\u6838\u5bf9\u5c4f\u5e55\u540e\u89e6\u5c4f\u786e\u8ba4\u3002",
            winner,dealer_player,yakuman_multiplier,(int)dealer_payment,
            (int)other_payment,(int)total);
    } else if(winner_is_dealer) {
        std::snprintf(message,sizeof(message),
            "\u56fa\u5b9a\u7f16\u53f7 P%d\uff08\u5f53\u524d\u5e84\u5bb6\uff09\u81ea\u6478\uff0c\u6309%d\u756a%d\u7b26\u751f\u6210\u9884\u89c8\uff1a\u53e6\u5916\u4e09\u5bb6\u5404\u4ed8%d\u70b9\uff0c\u5408\u8ba1%d\u70b9\uff1b\u4e0d\u542b\u672c\u573a\u548c\u4f9b\u6258\u3002\u8bf7\u6838\u5bf9\u5c4f\u5e55\u540e\u89e6\u5c4f\u786e\u8ba4\u3002",
            winner,han,fu,(int)other_payment,(int)total);
    } else {
        std::snprintf(message,sizeof(message),
            "\u56fa\u5b9a\u7f16\u53f7 P%d\u81ea\u6478\uff08\u5f53\u524d\u5e84\u5bb6\u4e3aP%d\uff09\uff0c\u6309%d\u756a%d\u7b26\u751f\u6210\u9884\u89c8\uff1a\u5e84\u5bb6\u4ed8%d\u70b9\uff0c\u53e6\u5916\u4e24\u5bb6\u5404\u4ed8%d\u70b9\uff0c\u5408\u8ba1%d\u70b9\uff1b\u4e0d\u542b\u672c\u573a\u548c\u4f9b\u6258\u3002\u8bf7\u6838\u5bf9\u5c4f\u5e55\u540e\u89e6\u5c4f\u786e\u8ba4\u3002",
            winner,dealer_player,han,fu,(int)dealer_payment,(int)other_payment,(int)total);
    }
    return esp_mcp_tool_result_add_text(result,message);
}
esp_err_t preview_tsumo_total_tool(const esp_mcp_property_list_t *properties,
                                   esp_mcp_tool_result_t *result)
{
    const int winner=esp_mcp_property_list_get_property_int(properties,"winner");
    const int points=esp_mcp_property_list_get_property_int(properties,"point_basis");
    if(winner<1 || winner>4 || points<100 || points>99900 || points%100!=0) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"\u53c2\u6570\u9519\u8bef\uff1awinner\u987b\u4e3a1\u81f34\uff0cpoint_basis\u987b\u4e3a100\u7684\u500d\u6570\u3002\u5206\u6570\u672a\u6539\u53d8\u3002");
    }
    if(!wanted) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"\u8bed\u97f3\u7ed3\u7b97\u5df2\u505c\u6b62\uff0c\u5206\u6570\u672a\u6539\u53d8\u3002");
    }
    if(!mahjong::tool_submit_tsumo_total((uint8_t)winner,points)) {
        esp_mcp_tool_result_set_is_error(result,true);
        return esp_mcp_tool_result_add_text(result,"\u81ea\u6478\u9884\u89c8\u672a\u63d0\u4ea4\u6216\u5df2\u6709\u5f85\u786e\u8ba4\u9884\u89c8\uff1b\u5206\u6570\u672a\u6539\u53d8\u3002\u8bf7\u5148\u67e5\u770b\u724c\u5c40\u5c4f\u5e55\u3002");
    }
    char message[224];
    std::snprintf(message,sizeof(message),
        "\u5df2\u8bc6\u522b\u4e3a\u548c\u724c\u8005\uff0c\u6309\u62a5\u51fa\u70b9\u6570\u57fa\u6570\u8ba1\u7b97\u5e84\u95f2\u5404\u5bb6\u81ea\u6478\u652f\u4ed8\u5e76\u751f\u6210\u9884\u89c8\uff1b\u5c1a\u672a\u8bb0\u5206\uff0c\u8bf7\u6838\u5bf9\u5c4f\u5e55\u4e0a\u6bcf\u5bb6\u7684\u652f\u4ed8\u91d1\u989d\u540e\u89e6\u5c4f\u786e\u8ba4\u3002");
    return esp_mcp_tool_result_add_text(result,message);
}
esp_mcp_t *create_tools()
{
    esp_mcp_t *engine=nullptr;
    if(esp_mcp_create(&engine)!=ESP_OK) return nullptr;
    auto query=esp_mcp_tool_create_ex("self.mahjong.get_state","\u96c0\u5e84\u724c\u5c40\u67e5\u8be2",
        "P1-P4 are fixed player IDs 1-4, independent of seat wind or dealer. Query the current hand state when needed.",get_state_tool);
    auto scoring=esp_mcp_tool_create_ex("self.mahjong.calculate_score","日麻番符点数计算",
        "Exact tiers: 满贯=mangan/5 han; 跳满=haneman/6; 倍满=baiman/8; 三倍满=sanbaiman/11; 役满=yakuman/13. Preserve 三; never downgrade sanbaiman to baiman. Clarify only if unclear. Speak the tier with its han count to distinguish them. Exact points come from device.",calculate_score_tool);
    auto reference=esp_mcp_tool_create_ex("self.mahjong.riichi_reference","日麻基础规则参考",
        "Use for riichi terminology and limit names. Use calculate_score for exact points.",rules_reference_tool);
    auto preview=esp_mcp_tool_create_ex("self.mahjong.preview_settlement","\u7ed3\u7b97\u4e0e\u724c\u5c40\u4fee\u6b63\u9884\u89c8",
        "Use for round, honba, sticks, riichi, draw and other hand updates. Round index: East 0-3, South 4-7, West 8-11. Keep combined changes in one command. P1-P4 are fixed IDs. For wins use preview_ron or a tsumo tool. Preview only; touch to commit.",preview_tool);
    auto ron=esp_mcp_tool_create_ex("self.mahjong.preview_ron","荣和结算预览",
        "A ron B: winner=A, discarder=B; A gives B: winner=B, discarder=A. Pass exactly one score form: limit OR points OR han+fu. Limits: 满贯=mangan; 跳满=haneman; 倍满=baiman/8 han; 三倍满=sanbaiman/11; 役满=yakuman. Preserve 三. For 2x-6x yakuman use han=13, fu=30, yakuman_multiplier=2..6. Call directly without get_state/calculate_score: device reads dealer/calculates score. Preview only; touch to commit. Brief reply, no repeat-confirm.",
        preview_ron_tool);
    auto transfer=esp_mcp_tool_create_ex("self.mahjong.preview_transfer","给点棒按荣和结算",
        "Compatibility alias: A gives B means winner=B and discarder=A. Prefer preview_ron. Touch confirmation commits.",
        preview_transfer_tool);
    // Preview changes only the pending UI request; it cannot commit points.
    // Publish accurate MCP hints instead of the default destructive-tool hint.
    if(!query || !scoring || !reference || !preview || !ron || !transfer ||
       esp_mcp_tool_set_annotations_json(query,"{\"readOnlyHint\":true,\"destructiveHint\":false,\"idempotentHint\":true,\"openWorldHint\":false}")!=ESP_OK ||
       esp_mcp_tool_set_annotations_json(scoring,"{\"readOnlyHint\":true,\"destructiveHint\":false,\"idempotentHint\":true,\"openWorldHint\":false}")!=ESP_OK ||
       esp_mcp_tool_set_annotations_json(reference,"{\"readOnlyHint\":true,\"destructiveHint\":false,\"idempotentHint\":true,\"openWorldHint\":false}")!=ESP_OK ||
       esp_mcp_tool_set_annotations_json(preview,"{\"readOnlyHint\":false,\"destructiveHint\":false,\"idempotentHint\":false,\"openWorldHint\":false}")!=ESP_OK ||
       esp_mcp_tool_set_annotations_json(ron,"{\"readOnlyHint\":false,\"destructiveHint\":false,\"idempotentHint\":false,\"openWorldHint\":false}")!=ESP_OK ||
       esp_mcp_tool_set_annotations_json(transfer,"{\"readOnlyHint\":false,\"destructiveHint\":false,\"idempotentHint\":false,\"openWorldHint\":false}")!=ESP_OK) {
        if(query) esp_mcp_tool_destroy(query);
        if(scoring) esp_mcp_tool_destroy(scoring);
        if(reference) esp_mcp_tool_destroy(reference);
        if(preview) esp_mcp_tool_destroy(preview);
        if(ron) esp_mcp_tool_destroy(ron);
        if(transfer) esp_mcp_tool_destroy(transfer);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    auto property=esp_mcp_property_create("command",ESP_MCP_PROPERTY_TYPE_STRING);
    if(!property || esp_mcp_tool_add_property(preview,property)!=ESP_OK) {
        if(property) esp_mcp_property_destroy(property);
        esp_mcp_tool_destroy(query);esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;
    }

    esp_mcp_property_t *ron_properties[7]={
        esp_mcp_property_create_with_range("winner",1,4),
        esp_mcp_property_create_with_range("discarder",1,4),
        esp_mcp_property_create_with_int_and_range("points",0,0,288000),
        esp_mcp_property_create_with_string("limit",""),
        esp_mcp_property_create_with_int_and_range("han",0,0,99),
        esp_mcp_property_create_with_int_and_range("fu",0,0,110),
        esp_mcp_property_create_with_int_and_range("yakuman_multiplier",0,0,6),
    };
    bool ron_property_added[7]={};
    bool ron_properties_ok=true;
    for(size_t i=0;i<7 && ron_properties_ok;i++) {
        if(!ron_properties[i] || esp_mcp_tool_add_property(ron,ron_properties[i])!=ESP_OK) {
            ron_properties_ok=false;
        } else {
            ron_property_added[i]=true;
        }
    }
    if(!ron_properties_ok) {
        for(size_t i=0;i<7;i++) if(ron_properties[i] && !ron_property_added[i]) esp_mcp_property_destroy(ron_properties[i]);
        esp_mcp_tool_destroy(query);esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;
    }

    esp_mcp_property_t *transfer_properties[3]={
        esp_mcp_property_create_with_range("payer",1,4),
        esp_mcp_property_create_with_range("receiver",1,4),
        esp_mcp_property_create_with_range("points",100,99900),
    };
    bool transfer_property_added[3]={false,false,false};
    bool transfer_properties_ok=true;
    for(size_t i=0;i<3 && transfer_properties_ok;i++) {
        if(!transfer_properties[i] || esp_mcp_tool_add_property(transfer,transfer_properties[i])!=ESP_OK) {
            transfer_properties_ok=false;
        } else {
            transfer_property_added[i]=true;
        }
    }
    if(!transfer_properties_ok) {
        for(size_t i=0;i<3;i++) if(transfer_properties[i] && !transfer_property_added[i]) esp_mcp_property_destroy(transfer_properties[i]);
        esp_mcp_tool_destroy(query);esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;
    }

    esp_mcp_property_t *score_properties[5]={
        esp_mcp_property_create_with_range("han",1,99),
        esp_mcp_property_create_with_range("fu",20,110),
        esp_mcp_property_create("winner_is_dealer",ESP_MCP_PROPERTY_TYPE_BOOLEAN),
        esp_mcp_property_create("win_type",ESP_MCP_PROPERTY_TYPE_STRING),
        esp_mcp_property_create_with_int_and_range("yakuman_multiplier",0,0,6),
    };
    bool score_property_added[5]={false,false,false,false,false};
    bool score_properties_ok=true;
    for(size_t i=0;i<5 && score_properties_ok;i++) {
        if(!score_properties[i] || esp_mcp_tool_add_property(scoring,score_properties[i])!=ESP_OK) {
            score_properties_ok=false;
        } else {
            score_property_added[i]=true;
        }
    }
    if(!score_properties_ok) {
        for(size_t i=0;i<5;i++) if(score_properties[i] && !score_property_added[i]) esp_mcp_property_destroy(score_properties[i]);
        esp_mcp_tool_destroy(query);esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;
    }

    if(esp_mcp_add_tool(engine,query)!=ESP_OK) {esp_mcp_tool_destroy(query);esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    if(esp_mcp_add_tool(engine,scoring)!=ESP_OK) {esp_mcp_tool_destroy(scoring);esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    if(esp_mcp_add_tool(engine,reference)!=ESP_OK) {esp_mcp_tool_destroy(reference);esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    if(esp_mcp_add_tool(engine,preview)!=ESP_OK) {esp_mcp_tool_destroy(preview);esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    if(esp_mcp_add_tool(engine,ron)!=ESP_OK) {esp_mcp_tool_destroy(ron);esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    if(esp_mcp_add_tool(engine,transfer)!=ESP_OK) {esp_mcp_tool_destroy(transfer);esp_mcp_destroy(engine);return nullptr;}
    auto tsumo_score=esp_mcp_tool_create_ex("self.mahjong.preview_tsumo_score","\u6309\u756a\u7b26\u81ea\u6478\u7ed3\u7b97\u9884\u89c8",
        "Tsumo by winner/han/fu OR winner/limit. Limits: 满贯=mangan; 跳满=haneman; 倍满=baiman/8 han; 三倍满=sanbaiman/11; 役满=yakuman. Preserve 三; no downgrade. Device calculates dealer status/shares. Preview only; touch to commit. Reply briefly with tier+han; do not repeat-confirm.",
        preview_tsumo_score_tool);
    if(!tsumo_score ||
       esp_mcp_tool_set_annotations_json(tsumo_score,"{\"readOnlyHint\":false,\"destructiveHint\":false,\"idempotentHint\":false,\"openWorldHint\":false}")!=ESP_OK) {
        if(tsumo_score) esp_mcp_tool_destroy(tsumo_score);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    esp_mcp_property_t *tsumo_properties[5]={
        esp_mcp_property_create_with_range("winner",1,4),
        esp_mcp_property_create_with_int_and_range("han",0,0,99),
        esp_mcp_property_create_with_int_and_range("fu",0,0,110),
        esp_mcp_property_create_with_int_and_range("yakuman_multiplier",0,0,6),
        esp_mcp_property_create_with_string("limit",""),
    };
    bool tsumo_property_added[5]={false,false,false,false,false};
    bool tsumo_properties_ok=true;
    for(size_t i=0;i<5 && tsumo_properties_ok;i++) {
        if(!tsumo_properties[i] || esp_mcp_tool_add_property(tsumo_score,tsumo_properties[i])!=ESP_OK) {
            tsumo_properties_ok=false;
        } else {
            tsumo_property_added[i]=true;
        }
    }
    if(!tsumo_properties_ok) {
        for(size_t i=0;i<5;i++) if(tsumo_properties[i] && !tsumo_property_added[i]) esp_mcp_property_destroy(tsumo_properties[i]);
        esp_mcp_tool_destroy(tsumo_score);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    if(esp_mcp_add_tool(engine,tsumo_score)!=ESP_OK) {
        esp_mcp_tool_destroy(tsumo_score);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    auto tsumo_total=esp_mcp_tool_create_ex("self.mahjong.preview_tsumo_total","\u81ea\u6478\u603b\u70b9\u6570\u7ed3\u7b97\u9884\u89c8",
        "Use only when the user states a tsumo base amount without han/fu. The device applies the dealer/child split and rounds each share up to 100 (non-dealer example: 1000 => 500/300/300). For han/fu or a named limit use preview_tsumo_score. Ron is never split. P1-P4 are fixed IDs.",
        preview_tsumo_total_tool);
    if(!tsumo_total ||
       esp_mcp_tool_set_annotations_json(tsumo_total,"{\"readOnlyHint\":false,\"destructiveHint\":false,\"idempotentHint\":false,\"openWorldHint\":false}")!=ESP_OK) {
        if(tsumo_total) esp_mcp_tool_destroy(tsumo_total);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    esp_mcp_property_t *total_properties[2]={
        esp_mcp_property_create_with_range("winner",1,4),
        esp_mcp_property_create_with_range("point_basis",100,99900),
    };
    bool total_property_added[2]={false,false};
    bool total_properties_ok=true;
    for(size_t i=0;i<2 && total_properties_ok;i++) {
        if(!total_properties[i] || esp_mcp_tool_add_property(tsumo_total,total_properties[i])!=ESP_OK) {
            total_properties_ok=false;
        } else {
            total_property_added[i]=true;
        }
    }
    if(!total_properties_ok) {
        for(size_t i=0;i<2;i++) if(total_properties[i] && !total_property_added[i]) esp_mcp_property_destroy(total_properties[i]);
        esp_mcp_tool_destroy(tsumo_total);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    if(esp_mcp_add_tool(engine,tsumo_total)!=ESP_OK) {
        esp_mcp_tool_destroy(tsumo_total);
        esp_mcp_destroy(engine);
        return nullptr;
    }
    return engine;
}
void audio_callback(const uint8_t *data,int len,void *)
{
    if(!wanted || !data || len<=0 || len>2048) return;
    reply_activity_ms=clock_ms();
    auto p=static_cast<Packet *>(heap_caps_malloc(sizeof(Packet),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!p) {transport_failed=true;return;}
    p->size=len;std::memcpy(p->data,data,len);
    if(xQueueSend(audio_queue,&p,0)!=pdTRUE) {free(p);transport_failed=true;}
}
void event_callback(esp_xiaozhi_chat_event_t event,void *data,void *)
{
    if(!wanted) return;
    if(event==ESP_XIAOZHI_CHAT_EVENT_CHAT_ERROR) {transport_failed=true;return;}
    if(event==ESP_XIAOZHI_CHAT_EVENT_CHAT_TEXT && data) {
        auto text=static_cast<esp_xiaozhi_chat_text_data_t *>(data);
        if(text->role==ESP_XIAOZHI_CHAT_TEXT_ROLE_USER && text->text && text->text[0]) {
            const int tier=mahjong_spoken_limit(text->text);
            recognized_limit=tier;
            utterance_received=true;
            ESP_LOGI("xiaozhi_app","Recognized named tier: %s",tier?mahjong_spoken_limit_token(tier):"none-or-ambiguous");
        }
    }
    if(event==ESP_XIAOZHI_CHAT_EVENT_CHAT_TTS_STATE && data) {
        auto t=static_cast<esp_xiaozhi_chat_tts_state_t *>(data);
        if(t->state==ESP_XIAOZHI_CHAT_TTS_STATE_START) {
            speech_done=false;reply_activity_ms=clock_ms();tts_started=true;
            ESP_LOGI("xiaozhi_app","TTS started");
        }
        if(t->state==ESP_XIAOZHI_CHAT_TTS_STATE_STOP) {
            speech_done=true;ESP_LOGI("xiaozhi_app","TTS stopped");
        }
    }
    // Server reboot/update commands are not application lifecycle commands.
}
void transport_event(void *,esp_event_base_t,int32_t id,void *)
{
    if(id==ESP_XIAOZHI_CHAT_EVENT_CONNECTED) connected=true;
    if(id==ESP_XIAOZHI_CHAT_EVENT_DISCONNECTED) connected=false;
    if(wanted && id==ESP_XIAOZHI_CHAT_EVENT_DISCONNECTED) transport_failed=true;
    if(wanted && (id==ESP_XIAOZHI_CHAT_EVENT_SERVER_GOODBYE || id==ESP_XIAOZHI_CHAT_EVENT_AUDIO_CHANNEL_CLOSED)) {
        server_closed=true;
        ESP_LOGI("xiaozhi_app","Server audio session closed");
    }
}
void cleanup()
{
    listening=false;
    if(chat) {esp_xiaozhi_chat_stop(chat);esp_xiaozhi_chat_deinit(chat);chat=0;}
    if(audio_open) {mahjong::audio_release(2);audio_open=false;}
    if(encoder) {esp_opus_enc_close(encoder);encoder=nullptr;}
    if(decoder) {esp_opus_dec_close(decoder);decoder=nullptr;}
    drain();speech_done=false;tts_started=false;utterance_received=false;server_closed=false;transport_failed=false;connected=false;stop_requested=false;reply_since=0;
}
bool connect_session()
{
    status_set(State::CONNECTING,"正在连接小智");
    if(!mahjong::network_online()) {status_set(State::ERROR,"请先在场风盘设置 Wi-Fi");return false;}
    esp_xiaozhi_chat_info_t info{};
    connection_probe("configuration begin");
    auto result=esp_xiaozhi_chat_get_info(&info);
    connection_probe("configuration end",result);
    if(result!=ESP_OK) {esp_xiaozhi_chat_free_info(&info);status_set(State::ERROR,"小智连接失败，请重试");return false;}
    if(!wanted) {esp_xiaozhi_chat_free_info(&info);return false;}
    if(info.has_activation_code) {
        std::string message="请在 xiaozhi.me 绑定\n验证码：";
        message+=info.activation_code?info.activation_code:"";
        esp_xiaozhi_chat_free_info(&info);status_set(State::ACTIVATION,message);return false;
    }
    esp_xiaozhi_chat_config_t config=ESP_XIAOZHI_CHAT_DEFAULT_CONFIG();
    config.audio_callback=audio_callback;config.event_callback=event_callback;
    config.has_mqtt_config=info.has_mqtt_config;config.has_websocket_config=info.has_websocket_config;
    esp_xiaozhi_chat_free_info(&info);
    config.mcp_engine=create_tools();config.owns_mcp_engine=true;
    if(!config.mcp_engine) {status_set(State::ERROR,"工具初始化失败");return false;}
    if(esp_xiaozhi_chat_init(&config,&chat)!=ESP_OK) {esp_mcp_destroy(config.mcp_engine);chat=0;status_set(State::ERROR,"小智初始化失败");return false;}
    connected=false;
    connection_probe("transport begin");
    result=esp_xiaozhi_chat_start(chat);
    if(result!=ESP_OK) {connection_probe("transport start failed",result);status_set(State::ERROR,"小智服务连接失败");return false;}
    // MQTT/WebSocket start is asynchronous. Send hello only after connection.
    const int64_t deadline=esp_timer_get_time()+15000000;
    while(wanted && !connected && !transport_failed && esp_timer_get_time()<deadline) vTaskDelay(pdMS_TO_TICKS(25));
    if(!wanted) return false;
    if(!connected || transport_failed) {connection_probe("transport failed",transport_failed?ESP_FAIL:ESP_ERR_TIMEOUT);status_set(State::ERROR,"小智服务连接超时，请重试");return false;}
    connection_probe("transport connected");
    esp_xiaozhi_chat_audio_t format{};format.format="opus";format.sample_rate=16000;format.channels=1;format.frame_duration=60;
    result=esp_xiaozhi_chat_open_audio_channel(chat,&format,nullptr,0);
    connection_probe("audio channel",result);
    if(result!=ESP_OK) {status_set(State::ERROR,"语音通道连接失败");return false;}
    esp_opus_enc_config_t enc=ESP_OPUS_ENC_CONFIG_DEFAULT();
    enc.sample_rate=16000;enc.channel=1;enc.bits_per_sample=16;enc.bitrate=24000;
    enc.frame_duration=ESP_OPUS_ENC_FRAME_DURATION_60_MS;enc.complexity=3;enc.enable_vbr=true;
    // Opus decodes at the requested output rate, including 24 kHz server speech.
    // Reserve up to 120 ms so a longer server packet also fits the PCM buffer.
    esp_opus_dec_cfg_t dec{};dec.sample_rate=16000;dec.channel=1;dec.frame_duration=ESP_OPUS_DEC_FRAME_DURATION_120_MS;dec.self_delimited=false;
    if(esp_opus_enc_open(&enc,sizeof(enc),&encoder)!=ESP_AUDIO_ERR_OK || esp_opus_dec_open(&dec,sizeof(dec),&decoder)!=ESP_AUDIO_ERR_OK) {status_set(State::ERROR,"音频编解码初始化失败");return false;}
    status_set(State::READY,"已连接，点击开始说话");return true;
}
void worker(void *)
{
    ESP_LOGI("xiaozhi_app","Voice stack: %lu bytes; internal heap free: %u, largest block: %u",
             (unsigned long)VOICE_STACK_BYTES,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    bool encode_reported=false,decode_reported=false;
    unsigned sent_frames=0,played_frames=0;
    voice_followup_t followup{};
    // All codec and protocol operations run here. Receive callbacks only enqueue.
    auto pcm=static_cast<int16_t *>(heap_caps_malloc(1920*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    auto encoded=static_cast<uint8_t *>(heap_caps_malloc(4096,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    while(!pcm || !encoded) {
        status_set(State::ERROR,"语音内存不足");
        vTaskDelay(pdMS_TO_TICKS(1000));
        if(!pcm) pcm=static_cast<int16_t *>(heap_caps_malloc(1920*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!encoded) encoded=static_cast<uint8_t *>(heap_caps_malloc(4096,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    }
    while(true) {
        if(!wanted) {voice_followup_cancel(&followup);if(chat) cleanup();vTaskDelay(pdMS_TO_TICKS(25));continue;}
        if(!chat && !connect_session()) {wanted=false;record_requested=false;cleanup();continue;}
        if(!wanted) continue;
        if(transport_failed) {wanted=false;cleanup();status_set(State::ERROR,"连接或音频中断，请重试");continue;}
        if(server_closed && (listening || uxQueueMessagesWaiting(audio_queue)==0)) {
            wanted=false;record_requested=false;cleanup();
            status_set(State::READY,"会话已结束，点击重新连接");continue;
        }
        if(voice_followup_take(&followup,clock_ms(),continuous.load(),mahjong::tool_pending())) record_requested=true;
        if(continuous && listening && utterance_received.exchange(false)) {
            listening=false;reply_since=esp_timer_get_time();reply_activity_ms=clock_ms();
            ESP_LOGI("xiaozhi_app","Automatic utterance complete; uploaded frames: %u",sent_frames);
            status_set(State::REPLY,"小智正在处理指令");
        }
        if(tts_started.exchange(false)) {
            // In auto mode the server ends listening; never upload the speaker's
            // reply back to the microphone while processing incoming audio.
            listening=false;
            reply_since=esp_timer_get_time();status_set(State::REPLY,"小智正在回复");
        }
        if(record_requested.exchange(false)) {
            recognized_limit=0;
            voice_followup_cancel(&followup);
            if(continuous && mahjong::tool_pending()) {
                status_set(State::READY,"请先到场风盘处理预览");continue;
            }
            esp_xiaozhi_chat_send_abort_speaking(chat,ESP_XIAOZHI_CHAT_ABORT_SPEAKING_REASON_STOP_LISTENING);
            drain();speech_done=false;tts_started=false;utterance_received=false;reply_since=0;sent_frames=played_frames=0;
            esp_opus_dec_reset(decoder);
            if(!audio_open) audio_open=mahjong::audio_claim(2);
            if(!audio_open) {status_set(State::ERROR,"音频设备忙，请稍后重试");continue;}
            const auto mode=continuous?ESP_XIAOZHI_CHAT_LISTENING_MODE_AUTO:ESP_XIAOZHI_CHAT_LISTENING_MODE_MANUAL;
            if(esp_xiaozhi_chat_send_start_listening(chat,mode)!=ESP_OK) {transport_failed=true;continue;}
            listening=true;stop_requested=false;listening_since=esp_timer_get_time();
            ESP_LOGI("xiaozhi_app","Listening mode: %s",continuous?"auto":"manual");
            status_set(State::LISTENING,continuous?"正在听，说完停顿即可\n点击可停止对话":"正在听，点击结束录音\n最长十二秒");
        }
        if(listening) {
            if(continuous && esp_timer_get_time()-listening_since>30000000) {
                wanted=false;record_requested=false;cleanup();voice_followup_cancel(&followup);
                status_set(State::READY,"等候超时，点击继续对话");continue;
            }
            if(stop_requested || (!continuous && esp_timer_get_time()-listening_since>12000000)) {
                listening=false;
                if(esp_xiaozhi_chat_send_stop_listening(chat)!=ESP_OK) {transport_failed=true;continue;}
                reply_since=esp_timer_get_time();reply_activity_ms=clock_ms();
                ESP_LOGI("xiaozhi_app","Recording stopped; uploaded frames: %u",sent_frames);
                status_set(State::REPLY,"小智正在处理结算指令");
            } else {
                if(!mahjong::audio_read(pcm,960)) {transport_failed=true;continue;}
                esp_audio_enc_in_frame_t in{};in.buffer=reinterpret_cast<uint8_t *>(pcm);in.len=1920;
                esp_audio_enc_out_frame_t out{};out.buffer=encoded;out.len=4096;
                if(esp_opus_enc_process(encoder,&in,&out)!=ESP_AUDIO_ERR_OK) {transport_failed=true;continue;}
                if(!encode_reported) {
                    ESP_LOGI("xiaozhi_app","First encoded frame; stack unused minimum: %u bytes",(unsigned)uxTaskGetStackHighWaterMark(nullptr));
                    encode_reported=true;
                }
                if(esp_xiaozhi_chat_send_audio_data(chat,reinterpret_cast<char *>(encoded),out.encoded_bytes)!=ESP_OK) transport_failed=true;
                else ++sent_frames;
            }
        } else {
            Packet *p=nullptr;
            if(xQueueReceive(audio_queue,&p,pdMS_TO_TICKS(20))==pdTRUE) {
                if(!audio_open) audio_open=mahjong::audio_claim(2);
                if(audio_open) {
                    esp_audio_dec_in_raw_t in{};in.buffer=p->data;in.len=p->size;
                    esp_audio_dec_out_frame_t out{};out.buffer=reinterpret_cast<uint8_t *>(pcm);out.len=3840;
                    esp_audio_dec_info_t info{};
                    if(esp_opus_dec_decode(decoder,&in,&out,&info)!=ESP_AUDIO_ERR_OK || !mahjong::audio_play(pcm,out.decoded_size/2)) transport_failed=true;
                    else if(!decode_reported) {
                        ESP_LOGI("xiaozhi_app","First played frame; stack unused minimum: %u bytes",(unsigned)uxTaskGetStackHighWaterMark(nullptr));
                        decode_reported=true;
                    }
                } else transport_failed=true;
                free(p);
                ++played_frames;
                reply_activity_ms=clock_ms();
            }
            if(reply_since && static_cast<uint32_t>(clock_ms()-reply_activity_ms.load())>45000) {
                ESP_LOGW("xiaozhi_app","Reply timed out; uploaded: %u, played: %u",sent_frames,played_frames);
                wanted=false;record_requested=false;cleanup();
                status_set(State::ERROR,"回复超时，点击重新连接");continue;
            }
            if(speech_done && uxQueueMessagesWaiting(audio_queue)==0) {
                ESP_LOGI("xiaozhi_app","Reply complete; played frames: %u",played_frames);
                speech_done=false;reply_since=0;
                if(audio_open) {mahjong::audio_release(2);audio_open=false;}
                const bool pending=mahjong::tool_pending();
                // Wait for playback tail, then open a fresh recording channel.
                // A pending score preview always pauses automatic follow-ups.
                voice_followup_schedule(&followup,clock_ms(),continuous.load(),pending);
                status_set(continuous && !pending?State::REPLY:State::READY,pending?"请到场风盘确认结算":continuous?"说完了，马上继续听":"点击开始下一次说话");
            }
        }
    }
}
}
bool start_service()
{
    if(started) return true;
    auto e=esp_event_loop_create_default();if(e!=ESP_OK && e!=ESP_ERR_INVALID_STATE) return false;
    audio_queue=xQueueCreate(24,sizeof(Packet *));if(!audio_queue) return false;
    if(esp_event_handler_register(ESP_XIAOZHI_CHAT_EVENTS,ESP_EVENT_ANY_ID,transport_event,nullptr)!=ESP_OK) {vQueueDelete(audio_queue);audio_queue=nullptr;return false;}
    started=xTaskCreate(worker,"xiaozhi_app",VOICE_STACK_BYTES,nullptr,4,nullptr)==pdPASS;return started;
}
void connect() {wanted=true;}
void listen() {wanted=true;record_requested=true;}
void stop_listening() {stop_requested=true;}
void disconnect() {wanted=false;record_requested=false;stop_requested=true;recognized_limit=0;status_set(State::OFF,"语音已停止");}
bool continuous_mode() {return continuous.load();}
void set_continuous_mode(bool enabled) {disconnect();continuous=enabled;}
Status status() {std::lock_guard<std::mutex> lock(mutex);return snapshot;}
void set_app_ids(int m,int x) {mahjong_id=m;xiaozhi_id=x;}
int mahjong_app_id() {return mahjong_id;}
int xiaozhi_app_id() {return xiaozhi_id;}
}
