# Intel PIN tracer

The included PIN tool `champsim_tracer.cpp` can be used to generate new traces.
It has been tested (April 2022) using PIN 3.22.

## Download and install PIN

Download the source of PIN from Intel's website, then build it in a location of your choice.

    wget https://software.intel.com/sites/landingpage/pintool/downloads/pin-3.22-98547-g7a303a835-gcc-linux.tar.gz
    tar zxf pin-3.22-98547-g7a303a835-gcc-linux.tar.gz
    cd pin-3.22-98547-g7a303a835-gcc-linux/source/tools
    make
    export PIN_ROOT=/your/path/to/pin

## Building the tracer

The provided makefile will generate `obj-intel64/champsim_tracer.so`.

    make
    $PIN_ROOT/pin -t obj-intel64/champsim_tracer.so -- <your program here>

The tracer writes one trace per thread (`<o>0.champsimtrace`, `<o>1.champsimtrace`, ...). Its options:
```
-o <name>            base name of the output files (default champsim.trace)
-skip_instr <n>      instructions to skip in each thread before tracing (default 0)
-max_instr <n>       instructions to trace in each thread (default 1,000,000; 0 = until the thread ends)
-sync 1              write synchronisation records (pthread mutexes, condition variables, barriers,
                     thread creation), which ChampSim needs to replay the threads in step (default 0)
-cpuid <file>        answer CPUID from this file, so the program sees another CPU (e.g. gem5's)
-start0 broadcast    start thread 0's trace at its first pthread_cond_broadcast
```
For example, to trace a 4-thread program with synchronisation records, 200 million instructions a thread:

    pin -t obj-intel64/champsim_tracer.so -o raw -sync 1 -max_instr 200000000 -- ./program -p4

Traces created with the champsim_tracer.so are approximately 64 bytes per instruction, but they generally compress down to less than a byte per instruction using xz compression.

