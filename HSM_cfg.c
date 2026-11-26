#include <stdio.h>
#include <string.h>
#include "HSM.h"

/*
 * 车载空调控制器面板 HSM 配置
 *
 * 状态层次：
 *   PanelOn（根）
 *     ├── Off       待机
 *     ├── Auto      自动空调
 *     └── Manual    手动空调（ctx 保存目标温度）
 *   Lockout         故障锁定（独立根状态）
 *
 * 分层职责：
 *   PanelOn 统一处理电源关、过温报警、硬件故障；
 *   子状态只处理自己关心的事件，其余返回 RET_IGNORED，由框架自动冒泡。
 */

/* ================= 测试轨迹记录（供 main.c 校验 entry/exit 顺序） ================= */
static char   g_trace[1024];
static size_t g_trace_len;

static void trace_add(const char* what) {
    int n = snprintf(g_trace + g_trace_len, sizeof(g_trace) - g_trace_len, "%s;", what);
    if (n > 0) g_trace_len += (size_t)n;
}

void hvac_trace_reset(void) { g_trace[0] = '\0'; g_trace_len = 0; }
const char* hvac_trace(void) { return g_trace; }

/* ================= 面板私有数据 ================= */
#define TEMP_MIN 16
#define TEMP_MAX 30
#define FAN_MIN  1
#define FAN_MAX  5
#define FAN_DEFAULT 3

static int g_fault_cnt = 0;   /* 过温报警计数 */
static int g_setpoint  = 24;  /* 目标温度 ℃ */
static int g_fan       = FAN_DEFAULT;  /* 风量档位 */

int hvac_fault_count(void) { return g_fault_cnt; }
int hvac_setpoint(void)    { return g_setpoint; }
int hvac_fan(void)         { return g_fan; }

/* ================= 通用 entry / exit ================= */
static void st_entry(State* me, Fsm* fsm) {
    (void)fsm;
    char buf[64];
    snprintf(buf, sizeof buf, "enter:%s", me->name);
    trace_add(buf);
    printf("    [entry] %s\n", me->name);
}

static void st_exit(State* me, Fsm* fsm) {
    (void)fsm;
    char buf[64];
    snprintf(buf, sizeof buf, "exit:%s", me->name);
    trace_add(buf);
    printf("    [exit ] %s\n", me->name);
}

/* PanelOn 的 entry 动作：上电/复位时清除报警并恢复默认风量 */
static void panel_entry(State* me, Fsm* fsm) {
    g_fault_cnt = 0;
    g_fan       = FAN_DEFAULT;
    st_entry(me, fsm);
}

/* ================= 各状态事件处理 ================= */
/* 根状态：电源关、过温、硬件故障由所有上电子状态共享 */
static Result panel_handle(State* me, Fsm* fsm, Event e) {
    (void)me;
    switch (e) {
    case EV_POWER_OFF:
        if (fsm->current == fsm->off) return RET_IGNORED;   /* 已关机，无操作 */
        printf("    [PanelOn] 电源关 -> 待机\n");
        fsm_transition(fsm, fsm->off);
        return RET_CONSUMED;

    case EV_OVERHEAT:
        if (fsm->current == fsm->off) return RET_IGNORED;   /* 关机状态不监测过温 */
        g_fault_cnt++;
        printf("    [PanelOn] 过温报警 #%d\n", g_fault_cnt);
        if (g_fault_cnt >= 2) {
            printf("    [PanelOn] 报警升级 -> 锁定\n");
            fsm_transition(fsm, fsm->lockout);
        }
        return RET_CONSUMED;

    case EV_FAULT:
        printf("    [PanelOn] 硬件故障 -> 锁定\n");
        fsm_transition(fsm, fsm->lockout);
        return RET_CONSUMED;

    default:
        return RET_IGNORED;      /* 交给分发循环继续向上（已到根则忽略） */
    }
}

/* Off：只有开机键能进入自动模式 */
static Result off_handle(State* me, Fsm* fsm, Event e) {
    (void)me;
    if (e == EV_POWER_ON) {
        printf("    [Off] 开机 -> 自动模式\n");
        fsm_transition(fsm, fsm->auto_mode);
        return RET_CONSUMED;
    }
    return RET_IGNORED;
}

/* Auto / Manual 共享的风量调节：1..5 档，越界保持 */
static Result fan_handle(Event e) {
    if (e == EV_FAN_UP) {
        if (g_fan < FAN_MAX) g_fan++;
        printf("    [Fan  ] 风量 = %d 档\n", g_fan);
        return RET_CONSUMED;
    }
    if (e == EV_FAN_DOWN) {
        if (g_fan > FAN_MIN) g_fan--;
        printf("    [Fan  ] 风量 = %d 档\n", g_fan);
        return RET_CONSUMED;
    }
    return RET_IGNORED;
}

/* Auto：手动键切到 Manual，风量键本地处理，其余冒泡给 PanelOn */
static Result auto_handle(State* me, Fsm* fsm, Event e) {
    (void)me;
    if (e == EV_MANUAL) {
        printf("    [Auto] 手动键 -> 手动模式\n");
        fsm_transition(fsm, fsm->manual);
        return RET_CONSUMED;
    }
    return fan_handle(e);
}

/* Manual：调温/调风、AUTO 键返回自动；电源、过温等冒泡给 PanelOn */
static Result manual_handle(State* me, Fsm* fsm, Event e) {
    int* sp = (int*)me->ctx;
    switch (e) {
    case EV_TEMP_UP:
        if (*sp < TEMP_MAX) (*sp)++;
        printf("    [Manual] 目标温度 = %d℃\n", *sp);
        return RET_CONSUMED;
    case EV_TEMP_DOWN:
        if (*sp > TEMP_MIN) (*sp)--;
        printf("    [Manual] 目标温度 = %d℃\n", *sp);
        return RET_CONSUMED;
    case EV_AUTO:
        printf("    [Manual] AUTO 键 -> 自动模式\n");
        fsm_transition(fsm, fsm->auto_mode);
        return RET_CONSUMED;
    default:
        return fan_handle(e);
    }
}

/* Lockout：只有复位键有效 */
static Result lockout_handle(State* me, Fsm* fsm, Event e) {
    (void)me;
    if (e == EV_RESET) {
        printf("    [Lockout] 复位 -> 待机\n");
        fsm_transition(fsm, fsm->off);
        return RET_CONSUMED;
    }
    return RET_IGNORED;
}

/* ================= 状态实例与状态机 ================= */
static State s_panel   = {"PanelOn", NULL,     panel_handle,   panel_entry, st_exit, NULL};
static State s_off     = {"Off",     &s_panel, off_handle,     st_entry,    st_exit, NULL};
static State s_auto    = {"Auto",    &s_panel, auto_handle,    st_entry,    st_exit, NULL};
static State s_manual  = {"Manual",  &s_panel, manual_handle,  st_entry,    st_exit, &g_setpoint};
static State s_lockout = {"Lockout", NULL,     lockout_handle, st_entry,    st_exit, NULL};

Fsm fsm = {
    .current   = &s_off,
    .panel     = &s_panel,
    .off       = &s_off,
    .auto_mode = &s_auto,
    .manual    = &s_manual,
    .lockout   = &s_lockout,
};
