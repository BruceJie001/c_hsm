#include "HSM.h"
#include <stdio.h>

static inline int get_depth(State* s) {
    int d = 0;
    while (s) {
        s = s->parent;
        d++;
    }
    return d;
}

static inline State* get_lca(State* s1, State* s2) {
    int d1 = get_depth(s1), d2 = get_depth(s2);
    while (d1 > d2) s1 = s1->parent;
    while (d2 > d1) s2 = s2->parent;
    while (s1 != s2) s1 = s1->parent, s2 = s2->parent;
    return s1;
}
/* ---- 冒泡分发 ---- */
void fsm_dispatch(Fsm* fsm, Event e) {
    printf("\n[EVENT] (leaf=%s)\n", fsm->current->name);
    for (State* s = fsm->current; s; s = s->parent) {
        if (s->handle(s, fsm, e) == RET_CONSUMED) return;
    }
    printf("    (ignored by all)\n");
}


void fsm_transition(Fsm* fsm, State* target) {
    /* ... 计算 LCA  ... */
    State* lca = get_lca(fsm->current, target);
    /* ... 逐层 exit ... */
    for (State* s = fsm->current; s != lca && s ; s = s->parent) {
        s->exit();
    }
    /* ... 逐层 entry ... */
    State *path[HSM_MAX_DEPTH];
    int i = 0;
    for (State* s = target; s != lca && s ; s = s->parent) {
        path[i++] = s;
    }
    for (int j = i - 1; j >= 0; j--) {
        path[j]->entry();
    }
    
    fsm->current = target;
    printf("    => leaf = %s\n", target->name);
}