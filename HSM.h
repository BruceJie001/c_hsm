#ifndef HSM_H
#define HSM_H

#define HSM_MAX_DEPTH (8)

/* ---- 车载空调面板事件 ---- */
typedef enum {
    EV_POWER_ON,    /* 开机键：Off -> Auto */
    EV_POWER_OFF,   /* 关机键：任意上电状态 -> Off（PanelOn 统一处理） */
    EV_AUTO,        /* AUTO 键：Manual -> Auto */
    EV_MANUAL,      /* 手动键：Auto -> Manual */
    EV_TEMP_UP,     /* 升温键：Manual 内目标温度 +1（上限 30℃） */
    EV_TEMP_DOWN,   /* 降温键：Manual 内目标温度 -1（下限 16℃） */
    EV_FAN_UP,      /* 风量 +1 档（Auto/Manual，上限 5 档） */
    EV_FAN_DOWN,    /* 风量 -1 档（Auto/Manual，下限 1 档） */
    EV_OVERHEAT,    /* 过温报警：PanelOn 计数，连续 2 次锁定 */
    EV_FAULT,       /* 硬件故障：PanelOn 处理 -> Lockout */
    EV_RESET        /* 复位键：Lockout -> Off */
} Event;

typedef enum { RET_CONSUMED, RET_IGNORED } Result;

typedef struct State State;
typedef struct Fsm   Fsm;

/* 每个状态 = 函数指针表 + 父指针 */
struct State {
    const char* name;
    State*      parent;
    Result    (*handle)(State* me, Fsm* fsm, Event e);
    void      (*entry)(State* me, Fsm* fsm);
    void      (*exit)(State* me, Fsm* fsm);
    void*       ctx;   /* 状态私有数据（如目标温度） */
};

/* 面板状态机：current 为当前叶子状态，其余为具名状态入口 */
struct Fsm {
    State* current;
    State* panel;      /* 根状态：面板上电 */
    State* off;        /* 待机 */
    State* auto_mode;  /* 自动空调（auto 是 C 关键字） */
    State* manual;     /* 手动空调 */
    State* lockout;    /* 故障锁定 */
};

extern void fsm_dispatch(Fsm* fsm, Event e);
extern void fsm_transition(Fsm* fsm, State* target);

#endif
