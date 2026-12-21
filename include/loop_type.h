#ifndef SIMPLE_PLAYBACK_LOOP_TYPE_H
#define SIMPLE_PLAYBACK_LOOP_TYPE_H

typedef enum loop_type {
    looptype_none,
    looptype_repeat,
    looptype_pingpong
} loop_type;

typedef enum play_start {
    play_start_sample,      // play starts at sample start
    play_start_loop,        // play starts at loop start
    play_start_arbitrary,   // play starts at arbitrary point set by user
} play_start;

#endif
