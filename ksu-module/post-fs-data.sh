#!/system/bin/sh
MODDIR=${0%/*}
insmod "$MODDIR/cpnv_volt_unlock.ko"
(
  sleep 25
  echo 'r:mnret cpnv_get_min_volt_offset mn=$retval' >> /sys/kernel/tracing/kprobe_events 2>/dev/null
  echo 'p:upd cpnv_update_profile_offset a0=%x0 a1=%x1 a2=%x2' >> /sys/kernel/tracing/kprobe_events 2>/dev/null
  echo 'p:ioe cpnv_ioctl cmd=%x1' >> /sys/kernel/tracing/kprobe_events 2>/dev/null
  echo 1 > /sys/kernel/tracing/events/kprobes/mnret/enable 2>/dev/null
  echo 1 > /sys/kernel/tracing/events/kprobes/upd/enable 2>/dev/null
  echo 1 > /sys/kernel/tracing/events/kprobes/ioe/enable 2>/dev/null
  echo 1 > /sys/kernel/tracing/tracing_on 2>/dev/null
) &
