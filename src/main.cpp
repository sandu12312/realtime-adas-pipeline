#include "Pipeline.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char* argv[]) {
    int num_frames = 30;
    if (argc > 1) num_frames = std::atoi(argv[1]);
    if (num_frames <= 0) num_frames = 30;

    std::printf("ADAS pipeline starting — %d frames at ~30 FPS\n\n", num_frames);

    Pipeline pipeline(num_frames);
    pipeline.run();
    pipeline.print_stats();

    return 0;
}
