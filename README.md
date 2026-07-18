# Rotarod-ESP32
Rotarod (a device to test laboratory mice motor function) control program for ESP32

# Description
A "Do It Yourself" Rotarod set-up for testing mice motor functions. 

# Materials
* Polystyrophoam sheets, 
* ESP32 Wroom module, 
* NEMA Stepper motor,
* Stepper motor driver,
* DC-DC 24 to 5V converter,
* Four 8-segment shift-register controlled LEDs 
* Seven push buttons
* Five NeoPixels
* Eight microswitches
* Threaded metal rod
* Six nuts and two washers for the threaded rod
* One coupler from stepper shaft to threaded rod
* Some soft foamy material for landing pads

# Operation principle
Standard motor function testing device for mice. Before placein a mice on a rotating bar push the "Ready" button. Device will start rotation with 4 RPM which is needed for mice placement and accustomisation. After all mice are placed push the "Start" button, rotation will accelerate from 4 to 40 RPM in 5 minutes. When a mice is no longer able to keep with the speed it will fall on the pressure plate, closing one of the microswitches under the pressure plate causing the corresponding timer to stop. When all timers are stopped (or the "Stop" button is pressed) device will decelerate and show the time for each mouse. In case of mice "cartweeling" instead of running, one can press the manual push-button on the corresponding lane to stop the timer manually.

# ESP32 pin assigment
* Chain-connected shift register controlled 8-segment LEDs.
 * * Data in - 13
 * * Clock - 12
 * * Latch - 14
* Neopixel 
 * * Neopixel data in - 16
* Stepper motor driver
 * * Step - 17
 * * Direction - 18
 * * Enable - 19
* Push buttons/microswitches
 * * "Start" - 25
 * * "Ready" - 26
 * * "Stop" - 27
 * * Stop first lane (both manual push button and microswitches) - 32
 * * Stop second lane - 33
 * * Stop third lane - 2
 * * Stop fourth lane - 4

# Total cost of the project
Total cost of hardware and materials, including PETG filament ~$120.
