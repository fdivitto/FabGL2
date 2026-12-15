/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - www.fabgl.com
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.

  This file is part of FabGL Library.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "fabgl.h"


// re-maps a number from one range to another


fabgl::VGADirectController DisplayController;
fabgl::PS2Controller       PS2Controller;
SoundGenerator             soundGenerator;
SquareWaveformGenerator    swg;

// sound effects
static void playSoundPic()  { soundGenerator.playEffect({ 2, 1, 127,  3, SoundEffectWave::Square,   127,  12,  977,   0, SoundEffectSweep::None }); }
static void playSoundTuc()  { soundGenerator.playEffect({ 5, 0, 127, 39, SoundEffectWave::Triangle, 127,  44,  352, 275, SoundEffectSweep::ToEnd }); }
static void playSoundPong() { soundGenerator.playEffect({ 0, 1, 127,  8, SoundEffectWave::Square,   100,  21,  392,   0, SoundEffectSweep::None }); }
static void playSoundOut()  { soundGenerator.playEffect({ 0, 1, 127,  8, SoundEffectWave::Square,   127,  75,  392,  10, SoundEffectSweep::ToEnd }); }

static void playSoundReset()
{
  soundGenerator.playEffect({ 0, 1, 127, 8, SoundEffectWave::Square, 127, 575, 3920, 10, SoundEffectSweep::ToEnd });
  soundGenerator.playEffect({ 0, 1, 127, 8, SoundEffectWave::Square, 127, 575,  320, 10, SoundEffectSweep::ToEnd });
}

#define TOPMARGIN 6
#define SIDEMARGIN 14
#define INITIALDIR (-M_PI/2+.5)
#define INITIALY 180
#define INITIALX 150
#define PADDLES 3

volatile double      objX    = INITIALX;
volatile double      objY    = INITIALY;
static double        objDir  = INITIALDIR;
static double        objVel  =  4;
static constexpr int objSize =  8;
static TaskHandle_t  mainTaskHandle;
static uint32_t      bgParkMillerState = 1;
long offGame = 0;

// just to avoid floating point calculations inside MyDirectDrawVGAController::drawScanline()
volatile int objIntX;
volatile int objIntY;

int nBricks = 0;
bool brickMap[8][12];

int paddlePos = 320/2;
int nPaddles = PADDLES;

GameControllerMouse      cMouse;
GameControllerKeys       cKeysArrows;


inline int fastRandom()
{
  bgParkMillerState = (uint64_t)bgParkMillerState * 48271 % 0x7fffffff;
  return bgParkMillerState % 4;
}


void IRAM_ATTR drawScanline(void * arg, uint8_t * dest, int scanLine)
{
  auto fgcolor = DisplayController.createRawPixel(RGB222(3, 3, 3));   
  auto white = DisplayController.createRawPixel(RGB222(3, 3, 3));   
  auto black = DisplayController.createRawPixel(RGB222(0, 0, 0));   
  auto bgcolor = DisplayController.createRawPixel(RGB222(0, 0, 0)); 

  if( scanLine >= 32 )
  {
    if(scanLine < 32+16)
    {
      bgcolor = DisplayController.createRawPixel(RGB222(1, 0, 0));
      fgcolor = DisplayController.createRawPixel(RGB222(3, 0, 0));
    }
    else if(scanLine < 32+16+16)
    {
      bgcolor = DisplayController.createRawPixel(RGB222(1, 0, 1));
      fgcolor = DisplayController.createRawPixel(RGB222(3, 0, 3));
    }
    else if(scanLine < 32+16+16+16)
    {
      bgcolor = DisplayController.createRawPixel(RGB222(0, 1, 0));     
      fgcolor = DisplayController.createRawPixel(RGB222(0, 3, 0));     
    }
    else if(scanLine < 32+16+16+16+16)
    {
      bgcolor = DisplayController.createRawPixel(RGB222(1, 1, 0));    
      fgcolor = DisplayController.createRawPixel(RGB222(3, 3, 0));     
    }
  }

  auto width = DisplayController.getViewPortWidth();

  // fill line with background color
  if( scanLine < TOPMARGIN)
    memset(dest+8, fgcolor, width-16);
  else
  {
    memset(dest, black, 16);
    memset(dest+319-15, black, 16);
    memset(dest+16, bgcolor, width-32);
    for( int ncompta = 8; ncompta < SIDEMARGIN; ncompta++)
    {
      VGA_PIXELINROW(dest, ncompta) = white;
      VGA_PIXELINROW(dest, 319-ncompta) = white;    
    }
  }  

  // fill object with foreground color
  if (scanLine >= objIntY - objSize / 2 && scanLine <= objIntY + objSize / 2) 
  {    
    for (int col = objIntX - objSize / 2; col < objIntX + objSize / 2; ++col)
        VGA_PIXELINROW(dest, col) = fgcolor;          
  }

  if (scanLine >= 184 && scanLine < 192 ) 
  {    
    for (int col = paddlePos - 16 ; col < paddlePos + 16; ++col) 
        VGA_PIXELINROW(dest, col) = white;         
  }
  
  // drawBricks 
  if( scanLine >= 32 && scanLine < (32+16+16+16+16) && scanLine % 8 != 0)
  for( int x = 0; x < 12*3*8; x++)
  {
    if( x%24 != 0 && x%24 != 23 && brickMap[(scanLine-32)/8][x/24])
      VGA_PIXELINROW(dest, x+16) = fgcolor;
  }

  if( scanLine >= 10 && scanLine <= 13 )
    for (int p = 0; p < nPaddles; p++)
      for( int x = 0; x < 10; x++)
        VGA_PIXELINROW(dest, 300 - x - p*14) = white;
  
  if (scanLine == DisplayController.getViewPortHeight() - 1) {
    // signal end of screen
    vTaskNotifyGiveFromISR(mainTaskHandle, NULL);
  }
}

void resetGame()
{
  memset( brickMap, true, sizeof(brickMap));
  nBricks = 12*8;
  objX = INITIALX;
  objIntX = objX;
  objY = INITIALY;
  objIntY = objY;
  objDir  = INITIALDIR;
  offGame = (uint32_t)(esp_timer_get_time() / 1000);
  nPaddles = PADDLES;

  playSoundReset();
}

void setup()
{

  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);
  cMouse = GameControllerMouse (0);
  cKeysArrows = GameControllerKeys (1, fabgl::VK_UP, fabgl::VK_DOWN, fabgl::VK_LEFT, fabgl::VK_RIGHT, fabgl::VK_RSHIFT, fabgl::VK_ESCAPE);

  mainTaskHandle = xTaskGetCurrentTaskHandle();

  DisplayController.begin();
  DisplayController.setDrawScanlineCallback(drawScanline);
  DisplayController.setResolution(VGA_320x200_75Hz);
  soundGenerator.setVolume(127);
  soundGenerator.play(true);
  soundGenerator.attach( &swg);

  resetGame();
  vTaskDelay(pdMS_TO_TICKS(3000));
}


void loop()
{
  if( (uint32_t)(esp_timer_get_time() / 1000) - offGame > 4000)
    offGame = false;
  
  // check brick collision
  static int oldbricky = -1;
  int brickx = (objIntX-16)/24;
  int bricky = (objIntY-32)/8;
  
  if( bricky >= 0 && bricky <8 && brickx < 12 && brickMap[bricky][brickx] )
  {
      brickMap[bricky][brickx] = false;
      nBricks--;      
      objDir = (( bricky != oldbricky ) ? 2 : 1) * M_PI - objDir;    
      playSoundPic();     
  }

  if( nBricks == 0) resetGame();
  
  // test collision with borders and bounce changing direction
  if (objX < objSize / 2 +SIDEMARGIN|| objX > DisplayController.getViewPortWidth() - objSize / 2-SIDEMARGIN)
  {
    objDir = M_PI - objDir;
    playSoundPong();
  }
  else if (objY < objSize / 2 +TOPMARGIN ) 
  {
    objDir = 2 * M_PI - objDir;    
    playSoundPong();
  }
  
  double sdir = sin(objDir);

  // check paddle collision  
  if ( !offGame && objX > paddlePos -(16+objSize/2) && objX < paddlePos +(16+objSize/2) && objY > 184-objSize/2 && objY< 192 && sdir >= 0)
  {    
    objDir = 2 * M_PI - objDir;      
    objDir += (objX - ((double)paddlePos))*((M_PI/2.0)/32.0);
    playSoundTuc();
  }

  if( !offGame )
  {
    sdir = sin(objDir);
    // calculate new coordinates  
    objX += objVel * cos(objDir);
    objY += objVel * sdir;
  }
  else
    objX = paddlePos +8;
    
  if(objY < 7) objY = 8;
  if( objX < 16  ) objX =  16 ;
  if( objX > 319-16 ) objX = 319-16;

  // Ball lost
  if(objY > 200) 
  {
    playSoundOut();
    offGame = (uint32_t)(esp_timer_get_time() / 1000);
    nPaddles--;
    if( nPaddles == -1)
      resetGame();
    else
    {
      objY = INITIALY;
      objDir  = INITIALDIR;      
    }
  }

  // convert object coordinate to integer
  objIntX = objX;
  objIntY = objY;

  oldbricky = bricky;

  cMouse.update();
  paddlePos += cMouse.getDX();
  if( cKeysArrows.isLeft() ) paddlePos -= 8;
  if( cKeysArrows.isRight() ) paddlePos += 8;
  if( cMouse.isButtonA() || cKeysArrows.isButtonA() )
    offGame = false;
  
  if( paddlePos < 32) paddlePos = 32; 
  if( paddlePos > 319-32) paddlePos = 319-32; 

  // wait for vertical sync
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
