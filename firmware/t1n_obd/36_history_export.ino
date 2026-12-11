// Read-only journal pages for offline analysis. Use the existing 512-byte SD
// scratch block: WebServer and historyQueryTick run sequentially on this task.
// No formatting, new history database, dynamic response String or ECU command.
void historyExportSend(){
 web.sendHeader("Cache-Control","no-store");
 if(!hReady){historyQueryError(503,"HISTORY_UNAVAILABLE","microSD history unavailable");return;}
 if(busy){historyQueryError(503,"DIAGNOSTIC_BUSY","Retry between diagnostic transactions");return;}
 const String tier=web.arg("tier"),offsetText=web.arg("offset");
 int index=tier=="recent"?0:tier=="15m"?1:tier=="daily"?2:-1;
 if(index<0||!offsetText.length()||offsetText.length()>10){historyQueryError(400,"INVALID_EXPORT","Choose recent, 15m or daily and a numeric record offset");return;}
 for(size_t i=0;i<offsetText.length();i++)if(!isdigit((unsigned char)offsetText[i])){historyQueryError(400,"INVALID_EXPORT","Invalid record offset");return;}
 const uint64_t offset=strtoull(offsetText.c_str(),nullptr,10);
 const uint32_t total=hRings[index].used;
 if(offset>total){historyQueryError(400,"INVALID_EXPORT","Record offset is beyond this journal");return;}
 File file=store().open(historyPath(hRings[index].path),"r");
 const uint32_t count=min(64UL,total-(uint32_t)offset),length=count*sizeof(HistoryRecord);
 if(count&&(!file||!file.seek((size_t)offset*sizeof(HistoryRecord),SeekSet))){if(file)file.close();historyQueryError(503,"HISTORY_READ_FAILED","Cannot read microSD journal page");return;}
 web.sendHeader("X-History-Format","fnv1a-le32-v1");
 web.sendHeader("X-History-Records",String(total));web.sendHeader("X-History-Offset",String((uint32_t)offset));
 web.sendHeader("X-History-Next-Serial",String(hRings[index].serial));
 web.setContentLength(length);web.send(200,"application/octet-stream","");
 for(uint32_t sent=0;sent<length;){
  const size_t bytes=min((size_t)sizeof(hQueryBlock),(size_t)(length-sent));
  const size_t got=file.read((uint8_t*)hQueryBlock,bytes);
  if(got!=bytes){if(file)file.close();hReadErrors++;hError="Cannot read microSD export page";web.client().stop();return;}
  web.sendContent((const char*)hQueryBlock,got);sent+=got;
 }
 if(file)file.close();
}
