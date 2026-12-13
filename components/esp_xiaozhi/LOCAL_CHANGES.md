# Local fixes to esp_xiaozhi 0.1.2

Upstream: Espressif esp-iot-solution, commit
`5d75f3f0dc499d9ed4b69284a3741187c2b75a70`, components/esp_xiaozhi.
The upstream Apache-2.0 license is retained in license.txt.

This component is selected by the application's dependency override_path and is
included in firmware source hashes. Changes:

- Send JSON-RPC error responses even when the MCP manager returns an error;
  release every manager-owned response buffer, and propagate transport failures.
- Bind MCP initialization and request tracking to the control connection's
  default context. Audio hello/goodbye no longer discard initialization. Keep
  the current audio session ID in outgoing envelopes. Clear MCP state on control
  connect/disconnect; protocol initialization validation remains enabled.
- Log incoming MCP method names without logging the complete payload here.

Run tools/test_host.py for the real MCP bridge regression with transport/manager
fakes, then tools/validate.py for the target build and package verification.
