#include "sched.h"
#include "MemMap/vmm.h"
#include "MemMap/kheap.h"

#define TASK_STACK_SIZE 32768

static Task tasks[MAX_TASKS];
static int current_task = 0;
static int sched_ready = 0;
static uint32_t saved_kernel_cr3 = 0;

void sched_init(uint32_t kernel_cr3) {
    saved_kernel_cr3 = kernel_cr3;

    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].id          = i;
        tasks[i].active      = 0;
        tasks[i].esp         = 0;
        tasks[i].cr3         = 0;
        tasks[i].kstack_base = 0;
    }

    // Slot 0 - Main kernel thread
    tasks[0].active = 1;
    tasks[0].cr3    = kernel_cr3;
    current_task    = 0;
    sched_ready     = 1;
}

int sched_create_task(uint32_t entry_point, uint32_t cr3) {
    if (!sched_ready || !entry_point || !cr3) return -1;

    __asm__ __volatile__("cli");

    int slot = -1;
    for (int i = 1; i < MAX_TASKS; i++) {
        if (!tasks[i].active) {
            slot = i;
            break;
        }
    }

    if (slot == -1) {
        __asm__ __volatile__("sti");
        return -1;
    }

    uint32_t stack_mem = (uint32_t)kmalloc(TASK_STACK_SIZE);
    if (!stack_mem) {
        __asm__ __volatile__("sti");
        return -1;
    }
    uint8_t* sb = (uint8_t*)stack_mem;
    for (uint32_t i = 0; i < TASK_STACK_SIZE; i++) sb[i] = 0;

    uint32_t* sp = (uint32_t*)(stack_mem + TASK_STACK_SIZE);

    // Return address in case the task exits via return
    *(--sp) = (uint32_t)sched_exit_current;

    // Return frame for iretd (EFLAGS, CS, EIP)
    *(--sp) = 0x00000202;  // EFLAGS
    *(--sp) = 0x08;        // CS
    *(--sp) = entry_point; // EIP

    // Frame for popad (EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI)
    *(--sp) = 0; // EAX
    *(--sp) = 0; // ECX
    *(--sp) = 0; // EDX
    *(--sp) = 0; // EBX
    *(--sp) = 0; // ESP (ignored popad)
    *(--sp) = 0; // EBP
    *(--sp) = 0; // ESI
    *(--sp) = 0; // EDI

    // Segment registers for pop ds/es/fs/gs
    *(--sp) = 0x10; // DS
    *(--sp) = 0x10; // ES
    *(--sp) = 0x10; // FS
    *(--sp) = 0x10; // GS

    tasks[slot].esp         = (uint32_t)sp;
    tasks[slot].cr3         = cr3;
    tasks[slot].kstack_base = stack_mem;
    tasks[slot].active      = 1;

    __asm__ __volatile__("sti");
    return slot;
}

void sched_exit_current(void) {
    __asm__ __volatile__("cli");
    if (current_task > 0) {
        tasks[current_task].active = 0;
    }
    __asm__ __volatile__("sti");
    while (1) {
        __asm__ __volatile__("hlt");
    }
}

void sched_set_current_cr3(uint32_t cr3) {
    if (sched_ready && current_task >= 0 && current_task < MAX_TASKS) {
        tasks[current_task].cr3 = cr3;
    }
}

uint32_t sched_get_kernel_cr3(void) {
    return saved_kernel_cr3;
}


static volatile int sched_lock_count = 0;

void sched_lock(void) {
    sched_lock_count++;
}

void sched_unlock(void) {
    if (sched_lock_count > 0) sched_lock_count--;
}

uint32_t sched_tick(uint32_t current_esp) {
    if (!sched_ready || sched_lock_count > 0) return current_esp;

    tasks[current_task].esp = current_esp;

    int next = current_task;
    for (int i = 1; i <= MAX_TASKS; i++) {
        int idx = (current_task + i) % MAX_TASKS;
        if (tasks[idx].active) {
            next = idx;
            break;
        }
    }

    if (next == current_task) {
        return current_esp;
    }

    uint32_t old_cr3 = tasks[current_task].cr3;
    current_task = next;
    if (tasks[current_task].cr3 != old_cr3) {
        vmm_switch_address_space(tasks[current_task].cr3);
    }
    return tasks[current_task].esp;
}

int sched_get_current_id(void) {
    return current_task;
}

void sched_set_task_name(int slot, const char* name) {
    if (slot < 0 || slot >= MAX_TASKS || !name) return;
    int i = 0;
    while (name[i] && i < 23) {
        tasks[slot].name[i] = name[i];
        i++;
    }
    tasks[slot].name[i] = '\0';
}

int sched_get_task_info(int slot, char* out_name, uint32_t* out_cr3) {
    if (slot < 0 || slot >= MAX_TASKS || !tasks[slot].active) return 0;
    if (out_name) {
        int i = 0;
        while (tasks[slot].name[i] && i < 23) {
            out_name[i] = tasks[slot].name[i];
            i++;
        }
        out_name[i] = '\0';
    }
    if (out_cr3) *out_cr3 = tasks[slot].cr3;
    return 1;
}

int sched_kill_task(int slot) {
    if (slot <= 0 || slot >= MAX_TASKS || slot == current_task) return 0;
    __asm__ __volatile__("cli");
    if (!tasks[slot].active) {
        __asm__ __volatile__("sti");
        return 0;
    }
    tasks[slot].active = 0;
    __asm__ __volatile__("sti");
    return 1;
}
