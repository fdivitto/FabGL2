// What fabgl::SoundGenerator needs to be linked on the Mac. The drum machine is played by the test: there is no output

#include "fabutils.h"


namespace fabgl {

void DAC_enableDMA()                                       { }
void DAC_outputEnable(gpio_num_t)                          { }
void I2S_moduleEnable(int)                                 { }
void I2S_moduleDisable(int)                                { }
int  calcI2STimingParams(int, int *, int *, int *, int *)  { return 0; }
int  isqrt(int x)                                          { return (int) sqrt((double) x); }
void esp_intr_alloc_pinnedToCore(int, int, intr_handler_t, void *, intr_handle_t *, int)  { }

VideoMode CurrentVideoMode::s_videoMode = VideoMode::None;
int       CoreUsage::s_busiestCore      = -1;

}
