;; what a program built for wasi-threads gets, so that it runs with waxos' threads
;; a slot has 16 bytes: whether it's used, thread's argument, & room for the id waxos gives
(module
  (import "waxos" "thread_new" (func $wt_new (param funcref i32 i32 i32 i32 i32) (result i32)))
  ;; program's own wasi_thread_start
  (import "program" "start" (func $entry (param i32 i32)))
  (import "program" "memory" (memory 1 65536 shared))
  ;; first spawn sets this, before there's another thread, & each thread has a copy
  (global $wt_page (mut i32) i32.const 0)
  (elem declare func $wt_begin)
  (func $wt_begin (param $s i32)
    local.get $s global.get $wt_page i32.sub i32.const 4 i32.shr_u
    local.get $s i32.load offset=4
    call $entry
    local.get $s i32.const 0 i32.atomic.store)
  (func $spawn (export "spawn") (param $x i32) (result i32)
    (local $s i32) (local $i i32) (local $e i32)
    global.get $wt_page i32.eqz
    if
      i32.const 1 memory.grow local.tee $s i32.const -1 i32.eq if i32.const -6 return end
      local.get $s i32.const 16 i32.shl global.set $wt_page
    end
    global.get $wt_page local.set $s
    loop $l
      local.get $s i32.const 16 i32.add local.set $s
      local.get $i i32.const 1 i32.add local.tee $i i32.const 4096 i32.eq if i32.const -6 return end
      local.get $s i32.const 0 i32.const 1 i32.atomic.rmw.cmpxchg br_if $l
    end
    local.get $s local.get $x i32.store offset=4
    ref.func $wt_begin local.get $s i32.const 0 i32.const 0 i32.const 0 local.get $s i32.const 8 i32.add
    call $wt_new local.tee $e
    if local.get $s i32.const 0 i32.atomic.store i32.const 0 local.get $e i32.sub return end
    local.get $i)
)
