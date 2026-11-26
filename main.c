#include <stdio.h>
#include <string.h>
#include "HSM.h"

extern Fsm fsm;
extern void        hvac_trace_reset(void);
extern const char* hvac_trace(void);
extern int         hvac_fault_count(void);
extern int         hvac_setpoint(void);
extern int         hvac_fan(void);

static int g_pass = 0;
static int g_fail = 0;

static void check(const char* name, int ok, const char* detail) {
    if (ok) {
        printf("[PASS] %s\n", name);
        g_pass++;
    } else {
        printf("[FAIL] %s  (%s)\n", name, detail);
        g_fail++;
    }
}

static void expect_state(const char* name, State* exp) {
    char detail[160];
    snprintf(detail, sizeof detail, "expected=%s actual=%s",
             exp->name, fsm.current->name);
    check(name, fsm.current == exp, detail);
}

static void expect_trace(const char* name, const char* exp) {
    char detail[600];
    snprintf(detail, sizeof detail, "expected='%s' actual='%s'",
             exp, hvac_trace());
    check(name, strcmp(hvac_trace(), exp) == 0, detail);
}

static void expect_int(const char* name, int exp, int act) {
    char detail[128];
    snprintf(detail, sizeof detail, "expected=%d actual=%d", exp, act);
    check(name, exp == act, detail);
}

int main(void) {
    printf("=== 车载空调面板 HSM 测试 ===\n");

    /* TC01 初始状态 */
    hvac_trace_reset();
    expect_state("TC01 初始处于 Off(待机)", fsm.off);

    /* TC02 无人处理的事件：Off 下按升温键，冒泡到根后仍被忽略 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_TEMP_UP);
    expect_state("TC02 Off 下升温键被忽略，状态保持", fsm.off);
    expect_trace("TC02 被忽略的事件不触发 entry/exit", "");

    /* TC03 Off --EV_POWER_ON--> Auto，LCA=PanelOn 不应退出/重入 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_ON);
    expect_state("TC03 开机键由 Off 进入 Auto", fsm.auto_mode);
    expect_trace("TC03 仅切换叶子，公共父状态不重入",
                 "exit:Off;enter:Auto;");

    /* TC04 Auto --EV_MANUAL--> Manual */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_MANUAL);
    expect_state("TC04 手动键由 Auto 进入 Manual", fsm.manual);
    expect_trace("TC04 LCA=PanelOn，只做叶子切换",
                 "exit:Auto;enter:Manual;");

    /* TC05 父状态公共处理：EV_OVERHEAT 冒泡到 PanelOn，首次不锁定 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_OVERHEAT);
    expect_state("TC05 首次过温仍停留在 Manual", fsm.manual);
    expect_int("TC05 报警计数为 1", 1, hvac_fault_count());
    expect_trace("TC05 事件被父状态消费，无状态切换", "");

    /* TC06 报警升级：连续第二次过温，Manual --(根)--> Lockout */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_OVERHEAT);
    expect_state("TC06 二次过温进入 Lockout", fsm.lockout);
    expect_trace("TC06 逐层 exit 直到根状态",
                 "exit:Manual;exit:PanelOn;enter:Lockout;");

    /* TC07 Lockout 下非复位事件全部忽略 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_ON);
    expect_state("TC07 锁定态下开机键无效", fsm.lockout);
    expect_trace("TC07 无任何 entry/exit", "");

    /* TC08 Lockout --EV_RESET--> Off，需要从根逐层 entry */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_RESET);
    expect_state("TC08 复位回到 Off", fsm.off);
    expect_int("TC08 PanelOn entry 动作清除报警计数", 0, hvac_fault_count());
    expect_trace("TC08 从根逐层进入 PanelOn -> Off",
                 "exit:Lockout;enter:PanelOn;enter:Off;");

    /* TC09 公共电源键：Auto 下 EV_POWER_OFF 由 PanelOn 统一处理 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_OFF);
    expect_state("TC09 Auto 下电源关回到 Off", fsm.off);
    expect_trace("TC09 事件由父状态处理，LCA=PanelOn",
                 "exit:Auto;enter:Off;");

    /* TC10 硬件故障：Auto --(根)--> Lockout */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_FAULT);
    expect_state("TC10 硬件故障直达 Lockout", fsm.lockout);
    expect_trace("TC10 逐层退出到根",
                 "exit:Auto;exit:PanelOn;enter:Lockout;");

    /* TC11 ctx 私有数据：Manual 下调温，状态不变 */
    fsm_dispatch(&fsm, EV_RESET);          /* Lockout -> Off */
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    fsm_dispatch(&fsm, EV_MANUAL);         /* Auto -> Manual */
    int sp0 = hvac_setpoint();
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_TEMP_UP);
    fsm_dispatch(&fsm, EV_TEMP_UP);
    expect_int("TC11 Manual 内两次升温 +2", sp0 + 2, hvac_setpoint());
    expect_trace("TC11 调温不产生状态切换", "");

    /* TC12 Manual --EV_AUTO--> Auto */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_AUTO);
    expect_state("TC12 AUTO 键由 Manual 返回 Auto", fsm.auto_mode);
    expect_trace("TC12 LCA=PanelOn，只切换叶子",
                 "exit:Manual;enter:Auto;");

    /* TC13 事件由正确的叶子处理：Auto 下升温键无效 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_TEMP_UP);
    expect_state("TC13 Auto 下升温键无效", fsm.auto_mode);
    expect_trace("TC13 无 entry/exit", "");

    /* TC14 自转换抑制：Off 下再按关机键不产生 exit/entry */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_OFF);      /* Auto -> Off */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_OFF);      /* Off 下关机键 -> 无操作 */
    expect_state("TC14 Off 下关机键保持 Off", fsm.off);
    expect_trace("TC14 自转换被抑制，无 entry/exit", "");

    /* ================= 风量档位边界 ================= */

    /* TC15 风量上限：1..5 档，超过 5 保持 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    hvac_trace_reset();
    for (int i = 0; i < 5; i++) fsm_dispatch(&fsm, EV_FAN_UP);
    expect_int("TC15 风量上限钳制为 5 档", 5, hvac_fan());
    fsm_dispatch(&fsm, EV_FAN_UP);
    expect_int("TC15 超过上限仍保持 5 档", 5, hvac_fan());
    expect_state("TC15 调风量不改变状态", fsm.auto_mode);
    expect_trace("TC15 无 entry/exit", "");

    /* TC16 风量下限：低于 1 档保持 */
    hvac_trace_reset();
    for (int i = 0; i < 6; i++) fsm_dispatch(&fsm, EV_FAN_DOWN);
    expect_int("TC16 风量下限钳制为 1 档", 1, hvac_fan());
    fsm_dispatch(&fsm, EV_FAN_DOWN);
    expect_int("TC16 低于下限仍保持 1 档", 1, hvac_fan());
    expect_trace("TC16 无 entry/exit", "");

    /* TC17 切到 Manual 后风量/温度仍可调 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_MANUAL);         /* Auto -> Manual */
    expect_trace("TC17 Auto->Manual 叶子切换", "exit:Auto;enter:Manual;");
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_FAN_UP);         /* 1 -> 2 */
    fsm_dispatch(&fsm, EV_TEMP_UP);        /* 26 -> 27 */
    expect_int("TC17 手动模式可调风量", 2, hvac_fan());
    expect_int("TC17 手动模式可调温度", 27, hvac_setpoint());
    expect_trace("TC17 调风/调温不改变状态", "");

    /* ================= 目标温度边界 ================= */

    /* TC18 温度上限 30℃ */
    hvac_trace_reset();
    for (int i = 0; i < 10; i++) fsm_dispatch(&fsm, EV_TEMP_UP);
    expect_int("TC18 目标温度上限钳制 30℃", 30, hvac_setpoint());
    fsm_dispatch(&fsm, EV_TEMP_UP);
    expect_int("TC18 超过上限仍保持 30℃", 30, hvac_setpoint());
    expect_trace("TC18 无 entry/exit", "");

    /* TC19 温度下限 16℃ */
    for (int i = 0; i < 20; i++) fsm_dispatch(&fsm, EV_TEMP_DOWN);
    expect_int("TC19 目标温度下限钳制 16℃", 16, hvac_setpoint());
    fsm_dispatch(&fsm, EV_TEMP_DOWN);
    expect_int("TC19 低于下限仍保持 16℃", 16, hvac_setpoint());

    /* TC20 风量/温度跨模式保持 */
    fsm_dispatch(&fsm, EV_AUTO);           /* Manual -> Auto */
    fsm_dispatch(&fsm, EV_MANUAL);         /* Auto -> Manual */
    expect_state("TC20 模式往返后回到 Manual", fsm.manual);
    expect_int("TC20 风量跨模式保持", 2, hvac_fan());
    expect_int("TC20 温度跨模式保持", 16, hvac_setpoint());

    /* ================= 关机/锁定态边界 ================= */

    /* TC21 Manual 关机由父状态处理，Off 下风量/温度/过温全部无效 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_OFF);
    expect_state("TC21 手动模式关机回到 Off", fsm.off);
    expect_trace("TC21 父状态处理，LCA=PanelOn", "exit:Manual;enter:Off;");
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_FAN_UP);
    fsm_dispatch(&fsm, EV_TEMP_DOWN);
    fsm_dispatch(&fsm, EV_OVERHEAT);
    expect_state("TC21 Off 下按键均被忽略", fsm.off);
    expect_int("TC21 Off 下风量保持", 2, hvac_fan());
    expect_int("TC21 Off 下温度保持", 16, hvac_setpoint());
    expect_int("TC21 Off 下过温不计入报警", 0, hvac_fault_count());
    expect_trace("TC21 无 entry/exit", "");

    /* TC22 Off 下硬件故障仍由父状态处理 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_FAULT);
    expect_state("TC22 Off 下硬件故障进入 Lockout", fsm.lockout);
    expect_trace("TC22 逐层退出到根",
                 "exit:Off;exit:PanelOn;enter:Lockout;");

    /* TC23 Lockout 下所有按键无效，数据保持不变 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_OVERHEAT);
    fsm_dispatch(&fsm, EV_TEMP_UP);
    fsm_dispatch(&fsm, EV_FAN_UP);
    fsm_dispatch(&fsm, EV_POWER_ON);
    expect_state("TC23 Lockout 下所有按键无效", fsm.lockout);
    expect_int("TC23 Lockout 下风量保持", 2, hvac_fan());
    expect_int("TC23 Lockout 下温度保持", 16, hvac_setpoint());
    expect_int("TC23 Lockout 下报警计数保持不变", 0, hvac_fault_count());
    expect_trace("TC23 无 entry/exit", "");

    /* TC24 复位：PanelOn entry 恢复默认风量并清报警 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_RESET);
    expect_state("TC24 复位回到 Off", fsm.off);
    expect_int("TC24 复位恢复默认风量 3 档", 3, hvac_fan());
    expect_int("TC24 复位清除报警计数", 0, hvac_fault_count());
    expect_int("TC24 复位不清除目标温度", 16, hvac_setpoint());
    expect_trace("TC24 从根逐层进入",
                 "exit:Lockout;enter:PanelOn;enter:Off;");

    /* TC25 非锁定态复位/重复开机/温度键无效 */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_RESET);          /* Off 下复位无效 */
    expect_state("TC25 Off 下复位无效", fsm.off);
    expect_trace("TC25 无 entry/exit", "");
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_RESET);
    fsm_dispatch(&fsm, EV_POWER_ON);
    fsm_dispatch(&fsm, EV_TEMP_DOWN);
    expect_state("TC25 Auto 下复位/重复开机/温度键均无效", fsm.auto_mode);
    expect_int("TC25 Auto 下温度保持", 16, hvac_setpoint());
    expect_trace("TC25 无 entry/exit", "");

    /* TC26 Manual 下关机由父状态处理 */
    fsm_dispatch(&fsm, EV_MANUAL);         /* Auto -> Manual */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_POWER_OFF);
    expect_state("TC26 Manual 下关机回到 Off", fsm.off);
    expect_trace("TC26 父状态处理，LCA=PanelOn", "exit:Manual;enter:Off;");

    /* TC27 报警计数跨模式累计，第二次过温从 Auto 锁定 */
    fsm_dispatch(&fsm, EV_POWER_ON);       /* Off -> Auto */
    fsm_dispatch(&fsm, EV_MANUAL);         /* Auto -> Manual */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_OVERHEAT);       /* 第 1 次 */
    expect_state("TC27 首次过温停留 Manual", fsm.manual);
    expect_int("TC27 报警计数为 1", 1, hvac_fault_count());
    expect_trace("TC27 无切换", "");
    fsm_dispatch(&fsm, EV_AUTO);           /* Manual -> Auto */
    hvac_trace_reset();
    fsm_dispatch(&fsm, EV_OVERHEAT);       /* 第 2 次，跨模式累计 */
    expect_state("TC27 跨模式累计后二次过温锁定", fsm.lockout);
    expect_trace("TC27 从 Auto 逐层退出到根",
                 "exit:Auto;exit:PanelOn;enter:Lockout;");

    printf("\n结果: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
