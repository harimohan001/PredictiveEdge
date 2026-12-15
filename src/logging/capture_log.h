#ifndef CAPTURE_LOG_H
#define CAPTURE_LOG_H
#include <stdio.h>
#include "../runtime/event_queue.h"
typedef struct {FILE *stream;char final[4096],partial[4096];} CaptureLog;
int capture_open(CaptureLog *,const Config *);
int capture_write(CaptureLog *,const Config *,const Event *);
/* Always closes. Publish only when success=true. Copy is not atomic. */
int capture_finish(CaptureLog *,bool);
#endif
