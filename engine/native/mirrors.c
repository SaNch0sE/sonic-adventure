/* a survey of what the game reaches that a machine without the console's
 * memory map lacks. with SA_MIRRORS=FILE in the environment, main RAM's views
 * but 0x8c000000's, and the console's device areas, are closed. each reach
 * into one faults, is written to FILE once by its instruction, and goes on:
 * the areas open for that one instruction, under the processor's trap flag.
 * Linux on x86-64 alone */
#define _GNU_SOURCE
#include "native.h"

#if defined(__linux__) && defined(__x86_64__)
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

#define TRAP_FLAG 0x100
#define AREAS 16
#define SEEN 0x10000

static struct {
    uintptr_t at;
    size_t size;
} areas[AREAS];
static int area_count;
static FILE *survey;
static uintptr_t seen[SEEN];
static struct sigaction before;

static void protect(int how)
{
    for (int i = 0; i < area_count; i++) {
        mprotect((void *)areas[i].at, areas[i].size, how);
    }
}

static void note(uintptr_t pc, uintptr_t address, int write)
{
    for (unsigned int slot = (unsigned int)(pc * 2654435761U) % SEEN;;
         slot = (slot + 1) % SEEN) {
        if (seen[slot] == pc) {
            return;
        }
        if (!seen[slot]) {
            seen[slot] = pc;
            fprintf(survey, "%#lx %s %#lx %lu\n", (unsigned long)pc,
                    write ? "writes" : "reads",
                    (unsigned long)(address - NATIVE_DOMAIN), native_vsyncs);
            fflush(survey);
            return;
        }
    }
}

static void reached(int signal, siginfo_t *info, void *context)
{
    ucontext_t *machine = context;
    greg_t *regs = machine->uc_mcontext.gregs;
    uintptr_t address = (uintptr_t)info->si_addr;

    for (int i = 0; i < area_count; i++) {
        if (address - areas[i].at < areas[i].size) {
            note((uintptr_t)regs[REG_RIP], address, (regs[REG_ERR] & 2) != 0);
            protect(PROT_READ | PROT_WRITE);
            regs[REG_EFL] |= TRAP_FLAG;
            return;
        }
    }
    before.sa_sigaction(signal, info, context);
}

static void stepped(int signal, siginfo_t *info, void *context)
{
    ucontext_t *machine = context;

    (void)signal, (void)info;
    machine->uc_mcontext.gregs[REG_EFL] &= ~(greg_t)TRAP_FLAG;
    protect(PROT_NONE);
}

void native_survey_area(void *at, size_t size)
{
    if (getenv("SA_MIRRORS") && area_count < AREAS) {
        areas[area_count].at = (uintptr_t)at;
        areas[area_count++].size = size;
    }
}

void native_survey_start(void)
{
    const char *path = getenv("SA_MIRRORS");
    struct sigaction action = {.sa_sigaction = reached,
                               .sa_flags = SA_SIGINFO | SA_ONSTACK};

    if (!path) {
        return;
    }
    if (!(survey = fopen(path, "w"))) {
        fprintf(stderr, "sa1: no survey at %s\n", path);
        exit(2);
    }
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, &before);
    action.sa_sigaction = stepped;
    sigaction(SIGTRAP, &action, NULL);
    protect(PROT_NONE);
}

void native_survey_open(const void *at)
{
    if (!survey) {
        return;
    }
    for (int i = 0; i < area_count; i++) {
        if ((uintptr_t)at - areas[i].at < areas[i].size) {
            note((uintptr_t)__builtin_return_address(0), (uintptr_t)at, 1);
        }
    }
    protect(PROT_READ | PROT_WRITE);
}

void native_survey_close(void)
{
    if (survey) {
        protect(PROT_NONE);
    }
}
#else
void native_survey_open(const void *at)
{
    (void)at;
}

void native_survey_close(void)
{
}

void native_survey_area(void *at, size_t size)
{
    (void)at, (void)size;
}

void native_survey_start(void)
{
}
#endif
