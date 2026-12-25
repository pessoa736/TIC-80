// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once

#include "tic.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

// A lock with its signal, and a thread with a deep stack: the little the
// checker and the language server client share, over pthreads or Windows.

// --- The threads --------------------------------------------------------------

#if defined(_WIN32)

typedef CRITICAL_SECTION Lock;
typedef CONDITION_VARIABLE Signal;
typedef HANDLE Thread;

static inline void lockInit(Lock* l, Signal* s)
{
    InitializeCriticalSection(l);
    InitializeConditionVariable(s);
}
static inline void lockFree(Lock* l, Signal* s)
{
    (void)s;
    DeleteCriticalSection(l);
}
static inline void lockTake(Lock* l)
{
    EnterCriticalSection(l);
}
static inline void lockGive(Lock* l)
{
    LeaveCriticalSection(l);
}
static inline void signalWait(Signal* s, Lock* l)
{
    SleepConditionVariableCS(s, l, INFINITE);
}
static inline void signalSend(Signal* s)
{
    WakeConditionVariable(s);
}

typedef unsigned(__stdcall* ThreadMain)(void*);

static inline bool threadStart(Thread* t, ThreadMain main, void* data)
{
    // a QuickJS running the compiler wants a deep stack
    *t = (HANDLE)_beginthreadex(NULL, 8 * 1024 * 1024, main, data, 0, NULL);
    return *t != NULL;
}

static inline void threadJoin(Thread t)
{
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}

#define THREAD_RESULT unsigned __stdcall
#define THREAD_RETURN 0

#else

typedef pthread_mutex_t Lock;
typedef pthread_cond_t Signal;
typedef pthread_t Thread;

static inline void lockInit(Lock* l, Signal* s)
{
    pthread_mutex_init(l, NULL);
    pthread_cond_init(s, NULL);
}
static inline void lockFree(Lock* l, Signal* s)
{
    pthread_mutex_destroy(l);
    pthread_cond_destroy(s);
}
static inline void lockTake(Lock* l)
{
    pthread_mutex_lock(l);
}
static inline void lockGive(Lock* l)
{
    pthread_mutex_unlock(l);
}
static inline void signalWait(Signal* s, Lock* l)
{
    pthread_cond_wait(s, l);
}
static inline void signalSend(Signal* s)
{
    pthread_cond_signal(s);
}

typedef void* (*ThreadMain)(void*);

static inline bool threadStart(Thread* t, ThreadMain main, void* data)
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    // a QuickJS running the compiler wants a deep stack
    pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
    const bool ok = pthread_create(t, &attr, main, data) == 0;
    pthread_attr_destroy(&attr);
    return ok;
}

static inline void threadJoin(Thread t)
{
    pthread_join(t, NULL);
}

#define THREAD_RESULT void*
#define THREAD_RETURN NULL

#endif

static inline char* dupText(const char* text)
{
    const size_t size = strlen(text) + 1;
    char* copy = malloc(size);

    if(copy)
        memcpy(copy, text, size);

    return copy;
}

