#ifndef HSM_H
#define HSM_H

#define HSM_MAX_DEPTH (8)

/* ---- 事件与结果 ---- */
typedef enum { EV_MOVE, EV_STOP, EV_ATTACK, EV_HURT, EV_DIE, EV_REVIVE } Event;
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
    void*       ctx;   /* 存放该状态的私有数据（如 hp） */
};


struct Fsm {
    State* current;
    State* alive;
    State* idle;
    State* walking;
    State* attacking;
    State* dead;
};


extern void fsm_dispatch(Fsm* fsm, Event e);
extern void fsm_transition(Fsm* fsm, State* target);
#endif