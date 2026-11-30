#ifndef EXPLORE_JOB_H
#define EXPLORE_JOB_H

#include <Ecore.h>

typedef struct Explore_Job Explore_Job;
typedef void (*Explore_Job_Work)(void *data, Ecore_Thread *thread);
typedef void (*Explore_Job_Done)(void *owner, void *data);

Eina_Bool explore_job_start(Explore_Job **slot, Explore_Job_Work work,
                            Explore_Job_Done done, Eina_Free_Cb destroy,
                            void *owner, void *data);
void explore_job_cancel(Explore_Job **slot);
void explore_jobs_drain(void);

#endif
