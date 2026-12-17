#pragma once
#include "audible_alerts.h"
#include "audible_board.h"
namespace audible {
enum class Command:uint8_t {Save,Preview,Acknowledge};
// tone: for Preview, the tone to play (Tone::Count plays the saved one).
struct Request {Command command=Command::Save;Settings settings{};uint32_t revision=0,generation=0;uint8_t rule=0;Tone tone=Tone::Count;};
struct View {
 Settings settings{};CriticalState custom[CustomCount]{};
 uint32_t revision=1,savedRevision=0,response=0;HardwareStatus hardware=HardwareStatus::DriverOff;
 bool saving=false,saveFailed=false;char message[128]="Audio staged; driver off.";
};
}
static audible::View audibleRead();
static bool audibleEnqueue(const audible::Request &request);
