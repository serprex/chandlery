;; what a program built for wasi-threads gets, so that it runs with waxos' threads
;; a slot has 16 bytes: whether it's used, thread's argument, & 8 for a clock's time
(module
  (import "waxos" "thread_new" (func $wt_new (param funcref i32 i32 i32 i32 i32) (result i32)))
  (import "waxos" "thread_wait32" (func $wt_os32 (param i32 i32 i64) (result i32)))
  (import "waxos" "thread_wait64" (func $wt_os64 (param i32 i64 i64) (result i32)))
  (import "wasi_snapshot_preview1" "clock_time_get" (func $wt_clock (param i32 i64 i32) (result i32)))
  ;; program's own wasi_thread_start
  (import "program" "start" (func $entry (param i32 i32)))
  (import "program" "memory" (memory 1 65536 shared))
  (global $wt_page (mut i32) i32.const 0)
  (global $wt_me (mut i32) i32.const 0)
  (elem declare func $wt_begin)
  (func $wt_ready (result i32)
    global.get $wt_page
    if (result i32) i32.const 1 else
      i32.const 1 memory.grow i32.const 16 i32.shl global.set $wt_page
      global.get $wt_page i32.const -65536 i32.eq
      if (result i32) i32.const 0 global.set $wt_page i32.const 0
      else global.get $wt_page global.set $wt_me i32.const 1 end
    end)
  (func $wt_at (param $a i32) (param $off i32) (param $size i32) (result i32)
    (local $r i32)
    local.get $a local.get $off i32.add local.tee $r
    local.get $a i32.lt_u if unreachable end
    local.get $r local.get $size i32.const 1 i32.sub i32.and if unreachable end
    local.get $r)
  (func $wt_wait32 (export "wait32") (param $a i32) (param $v i32) (param $t i64) (param $off i32) (result i32)
    local.get $a i32.const 4 local.get $v i64.extend_i32_u local.get $t local.get $off call $wt_waits)
  (func $wt_wait64 (export "wait64") (param $a i32) (param $v i64) (param $t i64) (param $off i32) (result i32)
    local.get $a i32.const 8 local.get $v local.get $t local.get $off call $wt_waits)
  (func $wt_waits (param $a i32) (param $size i32) (param $v i64) (param $t i64) (param $off i32) (result i32)
    (local $until i64) (local $e i32)
    local.get $a local.get $off local.get $size call $wt_at local.set $a
    local.get $t i64.const 0 i64.ge_s
    if
      call $wt_ready i32.eqz if unreachable end
      i32.const 1 i64.const 0 global.get $wt_me i32.const 8 i32.add call $wt_clock drop
      global.get $wt_me i64.load offset=8 local.get $t i64.add local.tee $until
      i64.const 0 i64.le_s if i64.const 0 local.set $until end
    end
    local.get $size i32.const 8 i32.eq
    if (result i32) local.get $a local.get $v local.get $until call $wt_os64
    else local.get $a local.get $v i32.wrap_i64 local.get $until call $wt_os32 end
    local.set $e
    local.get $e i32.const 6 i32.eq if i32.const 1 return end
    local.get $e i32.const 73 i32.eq if i32.const 2 return end
    local.get $e i32.const 21 i32.eq if unreachable end
    i32.const 0)
  (func $wt_begin (param $s i32)
    local.get $s global.set $wt_me
    local.get $s global.get $wt_page i32.sub i32.const 4 i32.shr_u
    local.get $s i32.load offset=4
    call $entry
    local.get $s i32.const 0 i32.atomic.store)
  (func $spawn (export "spawn") (param $x i32) (result i32)
    (local $s i32) (local $i i32) (local $e i32)
    call $wt_ready i32.eqz if i32.const -6 return end
    global.get $wt_page local.set $s
    loop $l
      local.get $s i32.const 16 i32.add local.set $s
      local.get $i i32.const 1 i32.add local.tee $i i32.const 4096 i32.eq if i32.const -6 return end
      local.get $s i32.const 0 i32.const 1 i32.atomic.rmw.cmpxchg br_if $l
    end
    local.get $s local.get $x i32.store offset=4
    ref.func $wt_begin local.get $s i32.const 0 i32.const 0 i32.const 0 global.get $wt_me i32.const 8 i32.add
    call $wt_new local.tee $e
    if local.get $s i32.const 0 i32.atomic.store i32.const 0 local.get $e i32.sub return end
    local.get $i)
)
