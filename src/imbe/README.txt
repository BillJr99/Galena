IMBE vocoder for P25 (encoder and decoder, fixed point).
"Project 25 IMBE Encoder/Decoder Fixed-Point implementation", developed by Pavel Yazev (pyazev@gmail.com),
Version 1.0, (c) 2009, as distributed with OP25 (github.com/boatbod/op25, gr-op25_repeater/lib/imbe_vocoder),
GPL-3.0. WaveX is GPL-3.0 too.
Changes for WaveX: C instead of C++ (the class's state as one set of globals, imbe_state.c; methods as functions),
round() renamed imbe_round(), no stdio/math.h. The code is otherwise as published.
