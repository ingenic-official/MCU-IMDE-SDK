# HMI message service

`hmi` is an optional component that carries messages between the UI layer and
the service layer. It provides three things:

- two message queues, one in each direction (UI -> service and service -> UI);
- a handler registry keyed by message type, holding one UI handler and one
  service handler per type;
- a three-tier fixed-block payload pool so message payloads never fragment the
  heap.

The component carries messages only. It has no dependency on LVGL or on any UI
code, and it does not render or touch the display.

## Directory layout

```text
components/hmi/
├── Kconfig                   CONFIG_COMPONENT_HMI
├── CMakeLists.txt            registers the "hmi" component
├── include/hmi_service.h     public API
├── src/hmi_service.c         queues, dispatcher threads, handler registry, pool
└── examples/                 standalone demo application
```

The developer guide is kept with the other component documents:
`doc/hmi开发者使用指南_CN.pdf` and `doc/md/hmi开发者使用指南_CN.md`.


## Example

`examples/` contains a standalone demo mirroring the old project's simplest
two-way business (ui_setble.c + ble_service.c), with the send and the receive
side kept separate:

- the UI toggles a BLE switch (`hmi_example_ui_send_to_service` -> `im_send_msg_to_service`):
  a pure control message, `cmd` only, no payload;
- the service handler dispatches on `cmd`, does the work, then reports the new
  state back (`hmi_example_service_send_state_to_ui` -> `im_send_message_to_ui`) with
  a small struct payload (`free_cb = NULL`, HMI copies it);
- the UI handler consumes the state update.

`msg_type` selects the handler, `cmd` the operation inside it. The other
payload style (caller-owned buffer with `free_cb`) is documented in
`doc/md/hmi开发者使用指南_CN.md`.



```text
tools/imde/bin/imde use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/hmi/examples configure
tools/imde/bin/imde build
```


## Payload modes

`msg.free_cb` selects how the payload is handled:

| `free_cb` | What the send call does | Who releases it |
|---|---|---|
| `NULL` | copies `len` bytes into the HMI pool and queues the copy; the caller may reuse its buffer as soon as the call returns | the dispatcher, back to the pool tier picked from `len` |
| non-NULL | passes the pointer through, no copy | the dispatcher calls `free_cb`, also when the send fails |

Copy mode rejects instead of falling back to the heap: a payload larger than
the biggest block (1120 B) or a full pool makes the send call return false,
nothing is queued, and the caller still owns the original buffer.

## Message flow

```text
producer (UI or service)
        │  im_send_msg_to_service() / im_send_message_to_ui()
        ▼
   FreeRTOS queue (depth 30, element = im_hmi_msg_t)
        │
        ▼
dispatcher thread ("im_process_ui_msg_thread" / "im_ui_update_thread")
        │  look up the handler registered for msg.msg_type
        ▼
handler registered with im_hmi_register_service_handler() / _ui_handler()
        │
        ▼
im_hmi_release_msg(): free_cb != NULL -> call it; otherwise return the copy to the pool
```

Both dispatcher threads are created by `im_hmi_service_init()` with 16 KiB
stacks. Handlers run in dispatcher context, so a slow handler delays every
message in that direction; long work must be queued to a business thread.

If no handler is registered for a message type the message is dropped and a
trace line is printed.



## Threading notes

- `im_hmi_register_*` and the dispatch lookup are serialised by a mutex, so
  handlers may be registered from any task.
- Handlers must not call `im_send_*` from inside the same direction in a way
  that can block forever: the UI direction waits up to 100 ms for queue space.
- Payload blocks are protected by a mutex, so allocation and release are safe
  from different tasks.
- `msg.data` is owned by the receiver until the handler returns; the dispatcher
  releases it afterwards. With `free_cb == NULL` the payload is an HMI-owned
  copy; with `free_cb != NULL` it is the producer's buffer and `free_cb` releases
  it. When a send is rejected, nothing is queued and the caller keeps its data.


## Limits

- 32 message types can be registered.
- 30 messages can be queued per direction.
- Copy mode is limited to 1120 bytes and to the pool block count; anything
  larger, or a full pool, rejects the message. Pass it by pointer with a
  non-NULL `free_cb` when you need bigger payloads.
- Payloads copied into the pool are released by the dispatcher; do not free
  them in the handler. A payload passed by pointer is released through its
  `free_cb`.
