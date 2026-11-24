#include <stdio.h>
#include "HSM.h"

/* ---- 示例：Alive 父状态统一处理 HURT ---- */
static int g_hp = 100;

static Result alive_handle(State* me, Fsm* fsm, Event e) {
    if (e == EV_HURT) {
        g_hp -= 25;
        printf("    HP=%d (handled by Alive)\n", g_hp);
        if (g_hp <= 0) fsm_transition(fsm, fsm->dead);
        return RET_CONSUMED;            /* 子状态自动继承 */
    }
    return RET_IGNORED;                 /* 交给更上层 */
}

static Result idle_handle(State* me, Fsm* fsm, Event e) {
    if (e == EV_MOVE)  { fsm_transition(fsm, fsm->walking);  return RET_CONSUMED; }
    return me->parent->handle(me->parent, fsm, e);   /* 显式冒泡：调用父状态 handle */
}

/* 状态实例初始化：parent 指针串起层次 */
static State s_alive  = {"Alive",     NULL,    alive_handle, NULL, NULL, NULL};
static State s_idle   = {"Idle",      &s_alive, idle_handle, NULL, NULL, NULL};
static State s_walk   = {"Walking",   &s_alive, NULL,        NULL, NULL, NULL};
static State s_attack = {"Attacking", &s_alive, NULL,        NULL, NULL, NULL};
static State s_dead   = {"Dead",      NULL,    NULL,         NULL, NULL, NULL};

Fsm fsm = {
    .current   = &s_idle,
    .alive     = &s_alive,
    .idle      = &s_idle,
    .walking   = &s_walk,
    .attacking = &s_attack,
    .dead      = &s_dead,
};
int main(void) {

    fsm_dispatch(&fsm, EV_MOVE);
    fsm_dispatch(&fsm, EV_HURT);   /* 冒泡到 alive_handle */
    fsm_dispatch(&fsm, EV_HURT);
    fsm_dispatch(&fsm, EV_HURT);
    fsm_dispatch(&fsm, EV_HURT);   /* HP=0 -> dead */
    return 0;
}