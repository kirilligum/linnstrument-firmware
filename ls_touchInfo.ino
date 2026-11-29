/************************** ls_touchInfo: LinnStrument TouchInfo methods **************************
Copyright 2023 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
***************************************************************************************************
These are the methods of the TouchInfo class, handling data related to the touch information of
each individual cell.
**************************************************************************************************/

// Each 32-sample block stores its first value and the low and high bits
// of its deltas. The initial block has wider deltas and stores all samples.
// Curves follow round(1016 * (x * (shape - x) + pow(x, exponent)) / shape),
// where x is the sample divided by 1016. The test checks each coefficient pair.
struct VelocityCurve {
  uint32_t unit[31];
  uint32_t twice[31];
  uint16_t base[31];
  uint16_t prefix[32];

  int operator[](uint16_t index) const {
    if (index < 32) return prefix[index];
    const uint8_t block = index / 32 - 1;
    const uint32_t range = ((uint32_t)1 << (index % 32)) - 1u;
    return base[block] + __builtin_popcountl(unit[block] & range) +
      2 * __builtin_popcountl(twice[block] & range);
  }
};

static const VelocityCurve Z_CURVE_HIGH = {
  {
    0x2000222au, 0x25249110u, 0x5ab55552u, 0x6db6db6bu, 0x5def7776u, 0x5fbf7ef7u,
    0x7ffbff7fu, 0x7ffffff7u, 0x7ffbffffu, 0x77fdffefu, 0x7bf7efefu, 0x6f7defbeu,
    0x77777bddu, 0x5bb77777u, 0x36edb6edu, 0x56db5b6du, 0x6b5ad6d6u, 0x55aad6adu,
    0x2d5556aau, 0x4aaaaaaau, 0x54aa9555u, 0x252a52a9u, 0x4a4a5252u, 0x2492924au,
    0x12489249u, 0x11222449u, 0x11108891u, 0x21084221u, 0x41042084u, 0x02040810u,
    0x00080402u,
  },
  {
    0x5fffffffu, 0x5adb6eefu, 0x254aaaadu, 0x12492494u, 0x22108889u, 0x20408108u,
    0x00040080u, 0x00000008u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u,
  },
  {
    286, 354, 408, 456, 498, 538, 575, 609,
    642, 673, 702, 730, 756, 780, 804, 826,
    847, 866, 885, 902, 917, 932, 946, 958,
    969, 979, 988, 996, 1003, 1009, 1013,
  },
  {
    0, 128, 148, 161, 172, 180, 188, 195,
    201, 206, 212, 216, 221, 225, 230, 234,
    237, 241, 245, 248, 251, 255, 258, 261,
    264, 267, 270, 273, 275, 278, 281, 283,
  },
};


static const VelocityCurve Z_CURVE_MEDIUM = {
  {
    0x40800212u, 0x52a4a244u, 0x56ad5555u, 0x36edb6d6u, 0x777bbbbbu, 0x7efdf7beu,
    0x5ffdfeffu, 0x7fffbfffu, 0x7fffffffu, 0x77fffdffu, 0x6ffbff7fu, 0x7bf7efefu,
    0x5efbdf7du, 0x3bddef7bu, 0x3b77777bu, 0x3b6eddbbu, 0x5b6db6edu, 0x6b6d6db6u,
    0x2d6d6b6bu, 0x56ad5ad5u, 0x2ab556abu, 0x5555555au, 0x29555555u, 0x52a9552au,
    0x252a52a5u, 0x4a4a5294u, 0x12924a4au, 0x44924924u, 0x11224892u, 0x22224448u,
    0x00222222u,
  },
  {
    0x3f7fffffu, 0x2d5b5dbbu, 0x2952aaaau, 0x49124929u, 0x08844444u, 0x01020841u,
    0x20020100u, 0x00004000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u,
  },
  {
    231, 296, 349, 395, 438, 477, 515, 550,
    583, 615, 645, 674, 702, 728, 753, 777,
    800, 822, 842, 862, 880, 898, 914, 930,
    944, 958, 970, 982, 992, 1002, 1010,
  },
  {
    0, 91, 107, 119, 128, 135, 142, 148,
    153, 158, 163, 167, 171, 175, 179, 182,
    186, 189, 193, 196, 199, 202, 205, 208,
    210, 213, 216, 218, 221, 224, 226, 229,
  },
};



static const VelocityCurve Z_CURVE_LOW = {
  {
    0x24410001u, 0x2aa95252u, 0x5adab56au, 0x5dbb6db6u, 0x7bddeeeeu, 0x6fbf7befu,
    0x3feff7f7u, 0x7bfffbffu, 0x7effffffu, 0x7fff7fffu, 0x7fffbfffu, 0x7effdfffu,
    0x77eff7fbu, 0x5f7dfbf7u, 0x7bef7df7u, 0x777bbdefu, 0x5dddddeeu, 0x76eeddddu,
    0x5b76ddbbu, 0x6db6db6du, 0x6dadb6dbu, 0x6d6b6b6du, 0x6b56b5adu, 0x56ab56b5u,
    0x2ad55aabu, 0x555555aau, 0x55555555u, 0x554aaaa5u, 0x52a552a9u, 0x294a54a9u,
    0x00529294u,
  },
  {
    0x5bbeffffu, 0x5556adadu, 0x25254a95u, 0x22449249u, 0x04221111u, 0x10408410u,
    0x40100808u, 0x04000400u, 0x01000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u,
  },
  {
    169, 230, 280, 325, 367, 407, 444, 480,
    514, 547, 578, 608, 638, 666, 693, 719,
    745, 769, 792, 815, 836, 857, 877, 896,
    914, 932, 948, 964, 979, 993, 1007,
  },
  {
    0, 53, 65, 74, 81, 87, 92, 97,
    101, 106, 109, 113, 117, 120, 123, 126,
    129, 132, 135, 138, 141, 143, 146, 148,
    151, 153, 156, 158, 160, 163, 165, 167,
  },
};

void initializeTouchInfo() {
  // Initialize the cells array, starting operating with no touched cells
  for (byte col = 0; col < NUMCOLS; ++col) {
    for (byte row = 0; row < NUMROWS; ++row) {
#ifdef TESTING_SENSOR_DISABLE
      cell(col, row).disabled = false;
#endif
      cell(col, row).touched = untouchedCell;
      cell(col, row).lastTouch = 0;
      cell(col, row).clearSensorData();
      cell(col, row).vcount = 0;
      cell(col, row).velocity = 0;
      cell(col, row).note = -1;
      cell(col, row).channel = -1;
      cell(col, row).octaveOffset = 0;
      cell(col, row).fxdPrevPressure = 0;
      cell(col, row).fxdPrevTimbre = FXD_CONST_255;
      cell(col, row).clearPhantoms();
    }
  }

  // Initialize the touch bitmasks
  for (byte col = 0; col < NUMCOLS; ++col) {
    rowsInColsTouched[col] = 0;
  }
  for (byte row = 0; row < NUMROWS; ++row) {
    colsInRowsTouched[row] = 0;
  }

  cellsTouched = 0;

  // Initialize the virtual touch info
  for (byte row = 0; row < NUMROWS; ++row) {
    virtualTouchInfo[row].split = 0;
    virtualTouchInfo[row].note = -1;
    virtualTouchInfo[row].channel = -1;
  }
}

// Calculate the velocity value by providing pressure (z) data.
//
// This function will return true when a new stable velocity value has been
// calculated. This is the moment when a new note should be sent out.
//
// The velocity is calculated using the slope of a linear regression algorithm:
//   ((n * sumXY) - sumX * sumY) / ((n * sumXSquared) - sumX * sumX)
//
// The X values are a linear progression from 0 to the number of samples, meaning
// that they can be pre-calculated beforehand and are the same for every press.
//
// An initial cooridinate with Y zero is always used (0,0), which causes the number
// of data points to be always one more than the number of velocity samples

// This element of the linear regression algorithm is constant based on the number of velocity samples 
const int VELOCITY_SXX = (VELOCITY_N * VELOCITY_SUMXSQ) - VELOCITY_SUMX * VELOCITY_SUMX;

inline byte scale1016to127(int v, boolean allowZero) {
  // reduce 1016 > 127 by dividing, but we do this so that values are rounded instead of truncated
  // we also assume that all values that are equal to zero are filtered out already, so the bottom
  // value is 1
  return constrain(((v * 10) + 40) / 80, allowZero ? 0 : 1, 127);
}

// since the velocity calculation is short-circuited to remain on the same cell,
// we don't need to store the temporary values independently for each cell, hence saving memory
static byte vcount1;
static unsigned short velSumY1;
static unsigned short velSumXY1;
static byte vcount2;
static unsigned short velSumY2;
static unsigned short velSumXY2;

// Re-initialize the velocity detection
void initVelocity() {
  vcount1 = 0;
  velSumY1 = 0;
  velSumXY1 = 0;

  vcount2 = 0;
  velSumY2 = 0;
  velSumXY2 = 0;

  sensorCell->vcount = 0;
  sensorCell->velocity = 0;
}

VelocityState calcVelocity(unsigned short z) {
  if (sensorCell->vcount < VELOCITY_TOTAL_SAMPLES) {

    // calculate the linear regression sums that are variable with the pressure
    if (sensorCell->vcount % 2 == 0) {
        velSumY1 += z;
        velSumXY1 += (vcount1 + VELOCITY_ZERO_POINTS) * z;
        vcount1 += 1;
    }
    else {
        velSumY2 += z;
        velSumXY2 += (vcount2 + VELOCITY_ZERO_POINTS) * z;
        vcount2 += 1;
    }

    sensorCell->vcount += 1;

    // when the number of samples are reached, calculate the final velocity
    if (sensorCell->vcount == VELOCITY_TOTAL_SAMPLES) {
      int scale;
      const VelocityCurve* curve;
      switch (Global.velocitySensitivity) {
        case velocityHigh:
          scale = VELOCITY_SCALE_HIGH;
          curve = &Z_CURVE_HIGH;
          break;
        case velocityMedium:
        default:
          scale = VELOCITY_SCALE_MEDIUM;
          curve = &Z_CURVE_MEDIUM;
          break;
        case velocityLow:
          scale = VELOCITY_SCALE_LOW;
          curve = &Z_CURVE_LOW;
          break;
      }
      int sxy1 = (VELOCITY_N * velSumXY1) - VELOCITY_SUMX * velSumY1;
      int slope1 = (*curve)[constrain((scale * sxy1) / VELOCITY_SXX, 1, 1016)];
      int sxy2 = (VELOCITY_N * velSumXY2) - VELOCITY_SUMX * velSumY2;
      int slope2 = (*curve)[constrain((scale * sxy2) / VELOCITY_SXX, 1, 1016)];

      int slope = FXD_TO_INT(fxdMinVelOffset + FXD_MUL(FXD_DIV(FXD_FROM_INT(slope1 + slope2), FXD_CONST_2), fxdVelRatio));

      slope = scale1016to127(slope, false);

      sensorCell->velocity = calcPreferredVelocity(slope);

      return velocityNew;
    }
    else {
      return velocityCalculating;
    }
  }

  return velocityCalculated;
}

byte calcPreferredVelocity(byte velocity) {
  // determine the preferred velocity based on the sensitivity settings
  if (Global.velocitySensitivity == velocityFixed) {
    return Global.valueForFixedVelocity;
  }
  else {
    return constrain(velocity, 1, 127);
  }
}

boolean TouchInfo::isCalculatingVelocity() {
  return sensorCell->vcount > 0 && sensorCell->vcount < VELOCITY_TOTAL_SAMPLES;
}

boolean TouchInfo::isPastDebounceDelay() {
    // dynamically adapt the debounce time based on whether the touch has moved a significant amount
    return calcTimeDelta(millis(), lastTouch) > (didMove ? 70 : 35);
}

void TouchInfo::shouldRefreshData() {
  shouldRefreshX = true;
  shouldRefreshY = true;
  shouldRefreshZ = true;
}

unsigned short TouchInfo::rawX() {
  refreshX();
  return currentRawX;
}

short TouchInfo::calibratedX() {
  refreshX();
  return currentCalibratedX;
}

inline void TouchInfo::refreshX() {
  if (shouldRefreshX) {
    currentRawX = readX(percentRawZ);
    currentCalibratedX = calculateCalibratedX(currentRawX);
    shouldRefreshX = false;

    // if this is the first X read for this touch...
    if (initialX == INVALID_DATA) {
      // store the calibrated X reference that corresponds to the cell's note without any pitch bend
      initialColumn = sensorCol;

      // store the initial X position
      initialX = currentCalibratedX;
      
      // if pitch quantize is on, the first X position becomes the center point and considered 0
      quantizationOffsetX = currentCalibratedX - FXD_TO_INT(fxdInitialReferenceX());
      
      fxdRateX = 0;
      lastMovedX = 0;
      lastValueX = INVALID_DATA;
    }
    else if (abs(initialX - currentCalibratedX) > CALX_QUARTER_UNIT) {
        didMove = true;
    }
  }
}

inline int32_t TouchInfo::fxdInitialReferenceX() {
  if (initialColumn == -1) {
    return 0;
  }
  return Device.calRows[initialColumn][0].fxdReferenceX;
}

unsigned short TouchInfo::rawY() {
  refreshY();
  return currentRawY;
}

inline void TouchInfo::refreshY() {
  if (shouldRefreshY) {
    currentRawY = readY(percentRawZ);
    currentCalibratedY = calculateCalibratedY(currentRawY);
    shouldRefreshY = false;

    // if this is the first Y read for this touch...
    if (initialY == -1) {
      // store the initial Y position
      initialY = currentCalibratedY;
    }
  }
}

byte TouchInfo::calibratedY() {
  refreshY();
  return currentCalibratedY;
}

unsigned short TouchInfo::rawZ() {
  refreshZ();
  return currentRawZ;
}

inline boolean TouchInfo::isMeaningfulTouch() {
  refreshZ();
  return velocityZ > 0;
}

inline boolean TouchInfo::isStableYTouch() {    
  return sensorCell->isMeaningfulTouch() && sensorCell->rawZ() > Device.sensorLoZ + Device.sensorRangeZ / 4;
}

inline boolean TouchInfo::isActiveTouch() {
  refreshZ();
  return featherTouch || velocityZ > 0 || pressureZ > 0;
}

const short CONTROL_VELOCITY = 127;
const short CONTROL_PRESSURE = 1016;

const short CONTROL_MODE_LOZ = 20;
const short STRUM_FEATHERZ = 20;
const short STRUM_LOZ = 20;
const short SWITCH_FEATHERZ = 120;
const short SWITCH_LOZ = 230;

inline unsigned short calculateSensorRangeZ() {
    return constrain(Device.sensorRangeZ + 127, 3 * 127, MAX_SENSOR_RANGE_Z - 127);
}

inline unsigned short calculatePreferredPressureRange(unsigned short sensorRangeZ) {
    // when in pressure sensitivity calibration mode, always use medium sensitivity
    PressureSensitivity pressureSensitivity = Global.pressureSensitivity;
    if (displayMode == displaySensorSensitivityZ) {
        pressureSensitivity = pressureMedium;
    }
    unsigned short sensorRangePressure = sensorRangeZ;
    switch (pressureSensitivity) {
      case pressureHigh:
        sensorRangePressure -= 254;
        break;
      case pressureMedium:
        sensorRangePressure -= 63;
        break;
      case pressureLow:
        sensorRangePressure += 127;
        break;
    }
    return sensorRangePressure;
}

inline void TouchInfo::refreshZ() {
  if (shouldRefreshZ) {
    // store the raw Z data for later comparisons and calculations
    unsigned short previousPreviousRawZ = previousRawZ;
    previousRawZ = currentRawZ;
    currentRawZ = readZ();
    featherTouch = false;
    velocityZ = 0;
    pressureZ = 0;

    shouldRefreshZ = false;

    if (controlModeActive && currentRawZ >= CONTROL_MODE_LOZ) {
      featherTouch = true;
      velocityZ = CONTROL_VELOCITY;
      pressureZ = CONTROL_PRESSURE;
      return;
    }

    unsigned short featherZ = Device.sensorFeatherZ;
    unsigned short loZ = Device.sensorLoZ;
    if (sensorCol == 0) {
      featherZ = SWITCH_FEATHERZ;
      loZ = SWITCH_LOZ;
    }
    else if (isStrummingSplit(sensorSplit) && displayMode == displayNormal) {
      featherZ = STRUM_FEATHERZ;
      loZ = STRUM_LOZ;
    }

    // if the raw touch is below feather touch, keep 0 for the Z values
    if (currentRawZ < featherZ) {
      if (previousRawZ > featherZ && velocity) {
        int x1 = previousPreviousRawZ - currentRawZ;
        int x2 = previousRawZ - currentRawZ;
        velocity = constrain((x1 + x2) / 5, 1, 127);
      }
      return;
    }

    // subtract minimum from value
    short usableZ = currentRawZ - loZ;

    // if it's below the acceptable minimum, store it as a feather touch
    if (usableZ <= 0) {
      featherTouch = true;
      return;
    }

    // the control switches always have maximum velocity and pressure
    if (sensorCol == 0) {
      velocityZ = CONTROL_VELOCITY;
      pressureZ = CONTROL_PRESSURE;
      return;
    }

    // calculate the velocity and pressure for the playing cells
    unsigned short sensorRange = calculateSensorRangeZ();

    unsigned short sensorRangeVelocity = sensorRange;
    switch (Global.velocitySensitivity) {
      case velocityHigh:
        sensorRangeVelocity -= 254;
        break;
      case velocityMedium:
        sensorRangeVelocity -= 63;
        break;
      case velocityLow:
        sensorRangeVelocity += 127;
        break;
      case velocityFixed:
        // no change
        break;
    }

    unsigned short sensorRangePressure = calculatePreferredPressureRange(sensorRange);

    unsigned short usableVelocityZ = constrain(usableZ, 1, sensorRangeVelocity);
    unsigned short usablePressureZ;
    if (Global.pressureAftertouch) {
      sensorRangePressure /= 5;
      usablePressureZ = constrain(usableZ - (sensorRangeVelocity - sensorRangePressure), 0, sensorRangePressure);
    }
    else {
      usablePressureZ = constrain(usableZ, 1, sensorRangePressure);
    }
    percentRawZ = (constrain(usableZ, 0, sensorRange) * 100) / sensorRange;

    int32_t fxd_usableVelocityZ = FXD_MUL(FXD_FROM_INT(usableVelocityZ), FXD_DIV(FXD_FROM_INT(MAX_SENSOR_RANGE_Z), FXD_FROM_INT(sensorRangeVelocity)));
    int32_t fxd_usablePressureZ = FXD_MUL(FXD_FROM_INT(usablePressureZ), FXD_DIV(FXD_FROM_INT(MAX_SENSOR_RANGE_Z), FXD_FROM_INT(sensorRangePressure)));

    // apply the sensitivity curve
    usableVelocityZ = FXD_TO_INT(fxd_usableVelocityZ);
    usablePressureZ = FXD_TO_INT(fxd_usablePressureZ);

    // scale the result and store it as a byte in the range 0-127
    velocityZ = scale1016to127(usableVelocityZ, false);
    pressureZ = constrain(usablePressureZ, 0, 1016);
  }
}

boolean TouchInfo::hasNote() {
  return note != -1 && channel != -1;
}

void TouchInfo::clearAllPhantoms() {
  if (hasPhantoms()) {
    cell(phantomCol1, phantomRow1).clearPhantoms();
    cell(phantomCol2, phantomRow1).clearPhantoms();
    cell(phantomCol1, phantomRow2).clearPhantoms();
    cell(phantomCol2, phantomRow2).clearPhantoms();
  }
}

void TouchInfo::clearPhantoms() {
  phantomSet = false;
  phantomCol1 = 0;
  phantomCol2 = 0;
  phantomRow1 = 0;
  phantomRow2 = 0;
}

boolean TouchInfo::hasPhantoms() {
  return phantomSet;
}

void TouchInfo::setPhantoms(byte col1, byte col2, byte row1, byte row2) {
  phantomSet = true;
  phantomCol1 = col1;
  phantomCol2 = col2;
  phantomRow1 = row1;
  phantomRow2 = row2;
}

boolean TouchInfo::isHigherPhantomPressure(short other) {
  return hasNote() || currentRawZ > other;
}

boolean TouchInfo::hasRogueSweepX() {
  return rogueSweepX;
}

boolean TouchInfo::hasUsableX() {
    return !phantomSet || !rogueSweepX;
}

void TouchInfo::clearMusicalData() {
  note = -1;
  channel = -1;
  octaveOffset = 0;
  fxdPrevPressure = 0;
  fxdPrevTimbre = FXD_CONST_255;
}

void TouchInfo::clearSensorData() {
  initialX = INVALID_DATA;
  initialColumn = -1;
  quantizationOffsetX = 0;
  currentRawX = 0;
  currentCalibratedX = 0;
  lastMovedX = 0;
  lastValueX = INVALID_DATA;
  fxdRateX = 0;
  fxdRateCountX = 0;
  shouldRefreshX = true;
  slideTransfer = false;
  rogueSweepX = false;
  initialY = -1;
  currentRawY = 0;
  currentCalibratedY = 0;
  shouldRefreshY = true;
  previousRawZ = 0;
  currentRawZ = 0;
  percentRawZ = 0;
  featherTouch = false;
  velocityZ = 0;
  pressureZ = 0;
  shouldRefreshZ = true;
  pendingReleaseCount = 0;
  didMove = false;
}

boolean VirtualTouchInfo::hasNote() {
  return note != -1 && channel != -1;
}

void VirtualTouchInfo::clearData() {
  split = 0;
  note = -1;
  channel = -1;
}

void VirtualTouchInfo::releaseNote() {
  if (hasNote()) {
    midiSendNoteOff(split, note, channel);

    releaseChannel(split, channel);
    clearData();
  }
}
