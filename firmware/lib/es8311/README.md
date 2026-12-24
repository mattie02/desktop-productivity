# ES8311 codec driver

Espressif's Apache-2.0 ES8311 driver, copied from this device's existing local
TAPE project (`cheap-yellow-test/lib/es8311`). Copyright and license notices
are preserved; see LICENSE.

Local changes in es8311.c route register access through Arduino Wire adapters
in sound.cpp so touch and codec share the same I2C driver under Arduino 3.
An allocation failure check was added to es8311_create.
