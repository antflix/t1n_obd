
static void persist(){
 const auto save=*reinterpret_cast<const AudibleSave*>(q.bytes.data());
 audiblePersist(save);audiblePublish();
}
int main(){
 fake::reset();audibleBegin();assert(!audibleRead().settings.enabled&&!fake::writes&&!fake::amp);
 assert(audibleRead().hardware==audible::HardwareStatus::DriverOff);
 audibleWorkerInitialize();audibleTick();auto view=audibleRead();assert(view.hardware==audible::HardwareStatus::Ready);
 assert(!fake::amp&&!fake::writes);audibleWorkerStep();assert(!fake::writes);
 const auto controls=fake::calls["codec-write"]+fake::calls["codec-read"];
 // Preview is explicit, quiet, finite, and independent of automatic enable.
 audible::Request request;request.command=audible::Command::Preview;
 assert(audibleEnqueue(request));audibleTick();assert(audibleScheduler.voice.priority==audible::Priority::Preview);
 for(now=1;now<181;now+=5)audibleWorkerStep();
 audibleWorkerStep();assert(!fake::amp&&!fake::channels&&fake::maxAmplitude<=1638);
 audibleTick();assert(audibleEnqueue(request));audibleTick();assert(audibleScheduler.voice.priority==audible::Priority::None);
 // A native Save shares the production queue, scheduler and versioned NVS.
 request={};request.revision=audibleRevision;request.settings=audibleRead().settings;
 request.settings.enabled=true;request.settings.volume=12;request.settings.rules[0].enabled=true;
 assert(audibleEnqueue(request));audibleTick();persist();assert(audibleRead().settings.enabled);
 audible::Settings loaded;assert(audible::decode(nvs.data(),nvs.size(),loaded)&&loaded.enabled&&loaded.volume==12);
 // Critical preempts the lower-priority sound; acknowledgement erases DMA.
 now=2200;audible::Request preview;preview.command=audible::Command::Preview;
 assert(audibleEnqueue(preview));audibleTick();audibleWorkerStep();int deletes=fake::calls["tx-delete"];
 criticalStates[0].active=true;criticalStates[0].fresh=true;criticalStates[0].sampleMs=now;criticalStates[0].generation=1;
 audibleTick();assert(audibleScheduler.voice.priority==audible::Priority::Critical);audibleWorkerStep();
 assert(fake::calls["tx-delete"]==deletes+1);
 criticalStates[0].acknowledged=true;audibleTick();audibleWorkerStep();assert(!fake::amp&&!fake::channels&&criticalStates[0].active);
 assert(fake::calls["codec-write"]+fake::calls["codec-read"]==controls);
 // A write failure publishes unavailable but cannot clear the visible warning.
 criticalStates[0].acknowledged=false;criticalStates[0].generation=2;audibleTick();
 fake::failOn["pcm-write"]=fake::calls["pcm-write"]+1;audibleWorkerStep();audibleTick();
 assert(audibleRead().hardware==audible::HardwareStatus::Failed&&!fake::amp&&criticalStates[0].active);
 audibleOutput.shutdown();fake::clean();
 puts("actual production worker: silent boot, explicit quiet preview/rate limit, shared native Save/NVS, critical preemption/ack, driver failure publication, visual warning intact, no runtime codec controls PASS");
}
