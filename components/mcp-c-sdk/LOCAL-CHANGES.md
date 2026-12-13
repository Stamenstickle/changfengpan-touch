# Local MCP SDK correction

Based on Espressif MCP C SDK 2.0.1, upstream commit
`001a3a10f668691b175887661c0cc3bf88e7b8d0` (Apache-2.0).

The SDK advertises properties with defaults as optional in `tools/list`, but its
`tools/call` dispatcher rejected omitted properties. The local dispatcher now
materializes those defaults using the original property type. Required properties
and explicit integer bounds retain their existing checks. This avoids retries
when a named-limit call omits numeric points, or a numeric call omits its limit.

The XiaoZhi dependency explicitly uses this local component. `tools/test_host.py`
executes the real dispatch callback and SDK property implementation, including
named-limit calls, optional defaults, required fields and bounds. OS storage
boundaries are stubbed for the host.

[简体中文](LOCAL-CHANGES.zh_CN.md)
