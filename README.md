# cpnv-volt-unlock

让 Xiaomi 15S Pro（dijun，GKI 6.18.21）的 **2.04GHz** 大核档位能够接受 **-20mV** 降压。

通过一个 kprobe 内核模块，在 CPNV 驱动的范围校验函数返回前放宽最低电压下限。

## 背景

小米调频界面里，2.04GHz 档的电压被限制在 `[-5mV, 0]`，尝试设置 -20mV 会被静默改回 -5mV。

反汇编 `cpnv.ko` 后确认真正的校验点在 `cpnv_update_profile_offset`：

```
14c8: ldr  w8, [x23]              ; raw offset
14cc: add  w21, w8, w22           ; value = offset + base
14d0: bl   get_freq_minmax_volt   ; <- range comes from here
14dc: cmp  w21, w2                ; vs min
14e0: b.lo reject                 ; unsigned compare!
14e4: cmp  w21, w3                ; vs max
14e8: b.hi reject
```

注意两点：

1. 范围来自 **`get_freq_minmax_volt(profile, freq, int *min, int *max)`** 的两个出参，
   而不是 `cpnv_get_min_volt_offset`（后者只服务 UI 的范围显示）。
2. `b.lo` 是 **无符号**比较，因此不能把 min 赋成负数——那样它变成 `0xFFFFFFE2`，
   任何真实电压都比它小，会**永远拒绝**。

本模块的做法是：保存 x2（min 输出指针），在函数返回后把 `*min` **在原值基础上减 `RELAX_MIN`**。

## 目录结构

```
src/          内核模块源码
build/        手工交叉编译所需文件（stub.s / vermagic.s / compile.bat）
prebuilt/     预编译 .ko（可直接使用）
ksu-module/   KernelSU 模块文件（开机自动加载）
```

## 构建

本机没有 Linux/WSL 时，可用 Android NDK 的 clang 手工编译：

```bat
:: 1. 编译源码（参数见 build/compile.bat，按需修改路径）
clang --target=aarch64-linux-gnu ... -c src/cpnv_volt_unlock.c -o cpnv_volt_unlock.o

:: 2. 编译 stub（PLT/ftrace trampoline 空段）与 vermagic
clang --target=aarch64-linux-gnu -c build/stub.s -o stub.o
clang --target=aarch64-linux-gnu -c build/vermagic.s -o vermagic.o

:: 3. 用内核自带链接脚本链接（这一步是关键，否则内核报 ENOEXEC）
ld.lld -r -T <kernel-src>/scripts/module.lds \
    cpnv_volt_unlock.o stub.o vermagic.o cpnv_volt_unlock.mod.o \
    -o cpnv_volt_unlock.ko
```

`cpnv_volt_unlock.mod.o` 来自 kbuild 生成的 `.mod.c`，提供 `name`/`depends`/`__versions`。

> 更好的做法是直接用 kbuild：`make -C <kernel-src> M=$PWD modules`，
> 但本机 WSL 不可用，故采用手工方式。

## 安装

把 `prebuilt/cpnv_volt_unlock.ko` 与 `ksu-module/` 下的文件放到：

```
/data/adb/modules/cpnv_volt_kprobe/
├── module.prop
├── post-fs-data.sh
└── cpnv_volt_unlock.ko
```

注意：

- `module.prop` 必须是 **UTF-8 无 BOM**，否则 `id` 会变成 `\ufeffid`，模块静默自启失败。
- 文件 SELinux 上下文应为 `u:object_r:system_file:s0`：

```sh
chcon -R u:object_r:system_file:s0 /data/adb/modules/cpnv_volt_kprobe
```

重启后模块自动加载。

## 验证

```sh
# 模块是否加载
cat /proc/modules | grep dijun_kprobe

# 内核日志应出现
dmesg | grep cpnv_volt
# cpnv_volt_unlock: hooked get_freq_minmax_volt, relax min by 30
```

然后在调频界面把 2.04GHz 设为 -20mV，点「保存并重启」。

预期日志：

```
Chip_ChipClient: update Profile :true
getAvailableProfileInfos: ... 2044800:[-20, 1]
```

## 回退

删除模块目录并重启即可，电压范围恢复出厂：

```sh
rm -rf /data/adb/modules/cpnv_volt_kprobe
```

## 注意

- 已实测：2.04GHz 接受 -20mV 且跨重启保持。
- **硬件在此电压下的长期稳定性未做压力测试**，请自行观察；出现不稳定请回退。
- 想更深降压，改 `src/cpnv_volt_unlock.c` 里的 `RELAX_MIN` 后重新编译。
- `RELAX_MIN` 是相对原下限的放宽量，不是绝对值。
