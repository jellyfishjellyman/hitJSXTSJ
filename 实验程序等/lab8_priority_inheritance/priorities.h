//*****************************************************************************
//
// priorities.h - Priorities for Experiment 8 FreeRTOS tasks.
//
//*****************************************************************************

#ifndef __PRIORITIES_H__
#define __PRIORITIES_H__

//*****************************************************************************
//
// The lab guide creates TASK0, TASK1 and TASK2 with original priorities from
// low to high, and uses PIP = 8 for the mutex.  FreeRTOS uses larger numeric
// values for higher priorities, so the application tasks are mapped below PIP
// and the fixed priority-inheritance ceiling is kept at 8.
//
//*****************************************************************************
#define PRIORITY_TASK0_LOW          5
#define PRIORITY_TASK1_MID          6
#define PRIORITY_TASK2_HIGH         7
#define PRIORITY_INHERITANCE_PIP    8

#endif // __PRIORITIES_H__
