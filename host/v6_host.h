/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
int v6_host_param(int argc,char **argv,int pos,int def,int minimum,int maximum);
void v6_host_conditions(int wmo,int hour);
int v6_host_run(const char *out,int argc,char **argv,bool exercise);
void v6_host_monitor(const char *out);
void v6_host_monitor_end(void);
