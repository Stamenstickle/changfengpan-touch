# 本地 MCP SDK 修正

基于 Espressif MCP C SDK 2.0.1，上游提交
`001a3a10f668691b175887661c0cc3bf88e7b8d0`，许可证为 Apache-2.0。

SDK 在 `tools/list` 中将有默认值的参数声明为可选，`tools/call` 却会拒绝
省略这些参数的请求。本地修正按原参数类型补入默认值，保留必填参数及
显式整数范围检查，避免限役指令省略点数或点数指令省略限役名称时反复重试。

小智的依赖显式使用此本地组件。`tools/test_host.py` 执行真实分发回调与 SDK
参数实现，覆盖限役调用、默认值、必填字段及越界；主机测试仅替代操作系统
存储边界。

[English](LOCAL-CHANGES.md)
