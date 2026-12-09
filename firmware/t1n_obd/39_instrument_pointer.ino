// Compatibility with the existing pointer / blower entry points. The shared
// runner owns the only pending state, scheduler lock and recovery semantics.
bool pointerOwns(){return operatorOwns();}
void pointerBegin(){operatorBegin();}
String pointerStatusJson(){return operatorStatusJson();}
bool pointerStart(){return operatorAction("start",10,0,true);}
bool pointerStop(){return operatorAction("stop",10,operatorCurrentJob(),false);}
bool pointerFinish(){return operatorAction("recover",10,operatorCurrentJob(),true);}
