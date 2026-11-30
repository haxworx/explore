#include "explore_job.h"

#include <stdlib.h>

struct Explore_Job
{
   EINA_INLIST;
   Explore_Job **slot;
   Ecore_Thread *thread;
   Explore_Job_Work work;
   Explore_Job_Done done;
   Eina_Free_Cb destroy;
   void *owner, *data;
   Eina_Bool starting;
};

static Eina_Inlist *explore_jobs;

static void
explore_job_free(Explore_Job *job)
{
   job->destroy(job->data);
   free(job);
}

static void
explore_job_work(void *data, Ecore_Thread *thread)
{
   Explore_Job *job;

   job = data;

   job->work(job->data, thread);
}

static void
explore_job_done(void *data, Ecore_Thread *thread)
{
   Explore_Job *job;

   job = data;

   if (job->starting) return;
   explore_jobs = eina_inlist_remove(explore_jobs, EINA_INLIST_GET(job));
   if (job->slot)
     {
        *job->slot = NULL;
        if (thread) job->done(job->owner, job->data);
     }
   explore_job_free(job);
}

static void
explore_job_cancelled(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   explore_job_done(data, NULL);
}

void
explore_job_cancel(Explore_Job **slot)
{
   Explore_Job *job;

   job = *slot;

   if (!job) return;
   *slot = NULL;
   job->slot = NULL;
   ecore_thread_cancel(job->thread);
}

Eina_Bool
explore_job_start(Explore_Job **slot, Explore_Job_Work work,
                  Explore_Job_Done done, Eina_Free_Cb destroy,
                  void *owner, void *data)
{
   Explore_Job *job;

   explore_job_cancel(slot);
   job = calloc(1, sizeof(*job));
   if (!job)
     {
        destroy(data);
        return EINA_FALSE;
     }
   job->slot = slot;
   job->work = work;
   job->done = done;
   job->destroy = destroy;
   job->owner = owner;
   job->data = data;
   job->starting = EINA_TRUE;
   job->thread = ecore_thread_run(explore_job_work, explore_job_done,
                                  explore_job_cancelled, job);
   job->starting = EINA_FALSE;
   if (!job->thread)
     {
        explore_job_free(job);
        return EINA_FALSE;
     }
   explore_jobs = eina_inlist_prepend(explore_jobs, EINA_INLIST_GET(job));
   *slot = job;
   return EINA_TRUE;
}

void
explore_jobs_drain(void)
{
   while (explore_jobs)
     {
        Explore_Job *job;
        Ecore_Thread *thread;

        job = EINA_INLIST_CONTAINER_GET(explore_jobs, Explore_Job);
        thread = job->thread;

        if (job->slot)
          {
             *job->slot = NULL;
             job->slot = NULL;
          }
        /* Cancellation may finish a queued job synchronously. */
        if (!ecore_thread_cancel(thread)) ecore_thread_wait(thread, 0.25);
     }
}
