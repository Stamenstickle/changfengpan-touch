#include "network_portal.hpp"
#include "mahjong_services.hpp"
#include "esp_http_server.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
extern "C" {
#include "portal_dns.h"
}
namespace mahjong {
namespace {
httpd_handle_t server=nullptr;
std::atomic<bool> dns_running{false}, dns_done{true};
// All user-provided text is assigned through textContent, never innerHTML.
const char page[]=R"HTML(<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>场风盘配网</title>
<style>body{font:18px system-ui;max-width:440px;margin:28px auto;padding:16px;color:#172634;background:#f4f7fa}input,select,button{box-sizing:border-box;width:100%;padding:14px;margin:8px 0;font:inherit}button{background:#116a60;color:white;border:0;border-radius:8px}#status{white-space:pre-wrap}label{display:block}input[type=checkbox]{width:auto}</style>
<h1>场风盘配网</h1><p>选择家里的 Wi-Fi，填写密码后连接。</p>
<button id="scan" type="button">重新扫描 Wi-Fi</button><select id="networks"><option value="">请选择 Wi-Fi，或在下方填写</option></select>
<form id="form"><label>Wi-Fi 名称<input id="ssid" maxlength="32" required autocomplete="off"></label>
<label>Wi-Fi 密码<input id="password" type="password" maxlength="63" autocomplete="off"></label>
<label><input id="show" type="checkbox">显示密码</label><button id="save">保存并连接</button></form><p id="status" role="status">正在读取状态…</p>
<p>若没有自动弹出此页面，请访问 http://192.168.4.1/ 。手机提示此热点无法上网时，请选择继续连接。</p>
<script>
const el=id=>document.getElementById(id);let submitted=false;
el('show').onchange=()=>el('password').type=el('show').checked?'text':'password';
el('networks').onchange=()=>{if(el('networks').value)el('ssid').value=el('networks').value};
async function networks(){try{const rows=await(await fetch('/api/networks')).json();el('networks').length=1;for(const row of rows){const o=document.createElement('option');o.value=row.ssid;o.textContent=row.ssid+' ('+row.rssi+' dBm)';el('networks').append(o)}}catch(e){}}
el('scan').onclick=async()=>{try{await fetch('/api/scan',{method:'POST'});el('status').textContent='正在扫描，请稍候…';setTimeout(networks,4000)}catch(e){el('status').textContent='请检查手机仍连接设备热点'}};
el('form').onsubmit=async e=>{e.preventDefault();el('save').disabled=true;try{const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid:el('ssid').value,password:el('password').value})});if(!r.ok)throw Error();submitted=true;el('password').value='';el('status').textContent='正在连接 Wi-Fi…'}catch(e){el('status').textContent='提交失败，请检查名称和密码（密码为空或至少8位）'}finally{el('save').disabled=false}};
async function status(){try{const s=await(await fetch('/api/status')).json();el('status').textContent=s.message+(s.online?'\n配网成功，可返回设备。热点稍后关闭。':'');if(s.online&&submitted)return}catch(e){if(submitted){el('status').textContent='设备热点可能已关闭，请查看设备上的联网状态。'}}setTimeout(status,2000)}
networks();status();setTimeout(networks,4000);
</script></html>)HTML";
esp_err_t json(httpd_req_t *r,const char *data)
{
    httpd_resp_set_type(r,"application/json; charset=utf-8");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_sendstr(r,data);
}
esp_err_t home(httpd_req_t *r)
{
    httpd_resp_set_type(r,"text/html; charset=utf-8");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_send(r,page,sizeof(page)-1);
}
esp_err_t redirect(httpd_req_t *r,httpd_err_code_t)
{
    httpd_resp_set_status(r,"302 Found");httpd_resp_set_hdr(r,"Location","http://192.168.4.1/");
    return httpd_resp_sendstr(r,"");
}
esp_err_t get_networks(httpd_req_t *r) {auto data=scanned_networks_json();return json(r,data.c_str());}
esp_err_t scan(httpd_req_t *r) {request_network_scan();return json(r,"{\"ok\":true}");}
esp_err_t status(httpd_req_t *r)
{
    auto s=network_status();auto j=cJSON_CreateObject();
    cJSON_AddBoolToObject(j,"online",s.online);cJSON_AddBoolToObject(j,"connecting",s.connecting);
    cJSON_AddStringToObject(j,"message",s.message.c_str());
    char *data=cJSON_PrintUnformatted(j);auto e=json(r,data?data:"{}");cJSON_free(data);cJSON_Delete(j);return e;
}
esp_err_t configure_request(httpd_req_t *r)
{
    if(r->content_len<=0 || r->content_len>512) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid size");
    char body[513]{};size_t n=0;
    while(n<r->content_len) {int got=httpd_req_recv(r,body+n,r->content_len-n);if(got<=0) return ESP_FAIL;n+=got;}
    auto j=cJSON_ParseWithLength(body,n);auto ssid=cJSON_GetObjectItemCaseSensitive(j,"ssid");auto pass=cJSON_GetObjectItemCaseSensitive(j,"password");
    bool valid=cJSON_IsString(ssid)&&cJSON_IsString(pass);
    if(valid) {size_t len=std::strlen(pass->valuestring);valid=(len==0||len>=8)&&configure(ssid->valuestring,pass->valuestring);}
    cJSON_Delete(j);std::memset(body,0,sizeof(body));
    if(!valid) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid Wi-Fi settings");
    return json(r,"{\"ok\":true}");
}
void dns_task(void *)
{
    int sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(sock>=0) {
        timeval timeout{.tv_sec=0,.tv_usec=200000};setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
        sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(53);local.sin_addr.s_addr=htonl(INADDR_ANY);
        if(bind(sock,reinterpret_cast<sockaddr *>(&local),sizeof(local))==0) {
            while(dns_running) {
                uint8_t query[512],reply[544];sockaddr_in peer{};socklen_t size=sizeof(peer);
                int n=recvfrom(sock,query,sizeof(query),0,reinterpret_cast<sockaddr *>(&peer),&size);
                if(n>0) {auto len=portal_dns_reply(query,n,reply,sizeof(reply));if(len) sendto(sock,reply,len,0,reinterpret_cast<sockaddr *>(&peer),size);}
            }
        }
        close(sock);
    }
    dns_done=true;vTaskDelete(nullptr);
}
}
bool portal_server_start()
{
    if(server) return true;
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();cfg.stack_size=6144;cfg.lru_purge_enable=true;cfg.recv_wait_timeout=3;cfg.send_wait_timeout=3;
    if(httpd_start(&server,&cfg)!=ESP_OK) return false;
    const httpd_uri_t routes[]={
        {.uri="/",.method=HTTP_GET,.handler=home},
        {.uri="/api/networks",.method=HTTP_GET,.handler=get_networks},
        {.uri="/api/scan",.method=HTTP_POST,.handler=scan},
        {.uri="/api/status",.method=HTTP_GET,.handler=status},
        {.uri="/api/config",.method=HTTP_POST,.handler=configure_request}
    };
    for(const auto &route:routes) if(httpd_register_uri_handler(server,&route)!=ESP_OK) {portal_server_stop();return false;}
    httpd_register_err_handler(server,HTTPD_404_NOT_FOUND,redirect);
    dns_done=false;dns_running=true;
    if(xTaskCreate(dns_task,"portal_dns",3072,nullptr,3,nullptr)!=pdPASS) {dns_done=true;portal_server_stop();return false;}
    return true;
}
void portal_server_stop()
{
    dns_running=false;
    if(server) {httpd_stop(server);server=nullptr;}
    while(!dns_done) vTaskDelay(pdMS_TO_TICKS(20));
}
}
