# _sys_prx_load_module_list: the guards extracted

The last of the six decorative handler tests. Its guards are now
`prx::load_list_check(count, list, ids)` in `runtime/src/lv2/prx.h`, called by the handler and by the test.

Verified by removing the `count < 0` and list-wrap guards from the real function: **5 failures**. Restored:
0 failures.

Note that a count of 0 is a legal no-op, not an error, and that 4 entries at `0xffffffe0` end exactly at
4 GiB and are accepted -- the boundary the test now pins from both sides.
