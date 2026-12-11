#include <stdlib.h>
#include "em_lesense.h"
#include "game.h"
#include "random.h"
#include "em_adc.h"

// Generate a seed with ADC
uint32_t get_seed_adc(void) {
  uint32_t output = 0;

  // Capture 32 samples
  for (uint32_t i = 0; i < 32; i++) {
      // Start a single ADC sequence
      ADC_Start(ADC0, adcStartSingle);
      // Wait for ADC sequence to complete
      while(!(ADC0->STATUS & _ADC_STATUS_SINGLEDV_MASK));
      // Get LSB from captured data and shift by i
      output |= (ADC_DataSingleGet(ADC0) & 1) << i;
  }
  return output;
}

// Put all available segments in an array
static uint32_t available_segments(segment_t segmentArr[]) {
  coordinate_t nodeIter;
  coordinate_t nodeNext;
  uint32_t segmentIdx = 0;

  // Iterate through all nodes
  for (uint32_t row = 0; row < NUMBER_OF_BOARD_ROWS; row++) {
      for (uint32_t col = 0; col < NUMBER_OF_BOARD_COLS; col++) {
          nodeIter.col = col;
          nodeIter.row = row;

          // Check if node is part of snake
          if (!is_node_in_snake(&nodeIter)) {
              // Add horizontal segment if node to the right is good too
              if (col + 1 < NUMBER_OF_BOARD_COLS) {
                  nodeNext.col = col + 1;
                  nodeNext.row = row;
                  if (!is_node_in_snake(&nodeNext)) {
                      segmentArr[segmentIdx].coord1 = nodeIter;
                      segmentArr[segmentIdx].coord2 = nodeNext;
                      segmentIdx++;
                  }
              }

              // Add vertical segment if node below is good too
              if (row + 1 < NUMBER_OF_BOARD_ROWS) {
                  nodeNext.col = col;
                  nodeNext.row = row + 1;
                  if (!is_node_in_snake(&nodeNext)) {
                      segmentArr[segmentIdx].coord1 = nodeIter;
                      segmentArr[segmentIdx].coord2 = nodeNext;
                      segmentIdx++;
                  }
              }
          }
      }
  }
  // Return number of segments
  return segmentIdx;
}

// Get a new food segment
// Return true if successful, false if there are no more available segments
bool new_food(segment_t *foodSegment) {
  // Get all available segments and the number of them
  segment_t segments[NUMBER_OF_SEGMENTS];
  uint32_t segmentCnt = available_segments(segments);

  // If there are available segments, pick one randomly
  if (segmentCnt > 0) {
    uint32_t selectedIdx = rand() % segmentCnt;
    *foodSegment = segments[selectedIdx];
  }

  return segmentCnt > 0;
}
