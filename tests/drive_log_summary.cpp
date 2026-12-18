#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "drive_log_summary.h"

int main(){
  using namespace drive_log;
  assert(startedEpoch("# T1N drive log 44, firmware x\n# Started 2026-12-18 14:03:22 UTC, scanner uptime 5 s\n")==1797602602u);
  assert(startedEpoch("# Started 1970-01-01 00:00:00 UTC")==0);  // before 2020: not a set clock
  assert(startedEpoch("# Started clock not set, scanner uptime 5 s")==0&&startedEpoch(nullptr)==0);
  assert(daysFromCivil(2000,3,1)==11017);
  const char *file=
    "# T1N drive log 7, firmware x\n# Started clock not set, scanner uptime 5 s\n"
    "elapsed_s,source,key,value,unit\n"
    "1.0,ECU,speed,0,km/h\n"
    "10.0,trip,miles,0.100,mi\n10.0,trip,gallons,0.0100,gal\n10.0,trip,max_mph,31,mph\n"
    "15.2,event,\"Drive log, link lost\",,\n"
    "20.0,trip,miles,2.500,mi\n20.0,trip,gallons,0.1250,gal\n20.0,trip,max_mph,48,mph\n"
    "23.4,ECU,rpm,800,rpm\n"
    "24.9,ECU,rpm,8";  // cut off by the restart
  Summary s;summarizeTail(file,strlen(file),true,s);
  assert(s.lastElapsed==23.4&&s.miles==2.5&&s.gallons==0.125&&s.maxMph==48);
  // A tail that starts mid-line skips the partial first line.
  const char *cut=strstr(file,"miles,2.500")-3;
  Summary t;summarizeTail(cut,strlen(cut),false,t);
  assert(isnan(t.miles)&&t.gallons==0.125&&t.lastElapsed==23.4);
  char row[200];
  indexRow(row,sizeof(row),"drive-00007.csv",0,s,1.25,4096);
  assert(!strcmp(row,"drive-00007.csv,0,23,2.50,0.100,0.125,20.0,48,,,4096\n"));
  // An old file without trip rows: duration only, blank economy.
  Summary u;summarizeTail("elapsed_s,source,key,value,unit\n3.0,ECU,rpm,700,rpm\n",56,true,u);
  indexRow(row,sizeof(row),"drive-00001.csv",1797602602u,u,1,100);
  assert(!strcmp(row,"drive-00001.csv,1797602602,3,0.00,0.000,0.000,,,,,100\n"));
  puts("Drive log recovery: start time, last row, trip totals, cut lines and the index row PASS");
}
