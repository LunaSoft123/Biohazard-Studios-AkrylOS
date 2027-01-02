#ifndef SCHED_H
#define SCHED_H

#include <stdint.h>

#define MAX_TASKS 32

typedef struct {
    int id;
    int active;
    uint32_t esp;
    uint32_t cr3;
    uint32_t kstack_base;
    char name[24];
} Task;

void sched_set_task_name(int slot, const char* name);
int  sched_get_task_info(int slot, char* out_name, uint32_t* out_cr3);
int  sched_kill_task(int slot);
void sched_init(uint32_t kernel_cr3);
int  sched_create_task(uint32_t entry_point, uint32_t cr3);
void sched_exit_current(void);
uint32_t sched_tick(uint32_t current_esp);
int  sched_get_current_id(void);
void sched_set_current_cr3(uint32_t cr3);
uint32_t sched_get_kernel_cr3(void);
void sched_lock(void);
void sched_unlock(void);

#endif
