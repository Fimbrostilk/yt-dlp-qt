#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char *argv[]) {
    std::string outDir = ".";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "-P") {
            outDir = argv[i + 1];
            break;
        }
    }
    const std::string outFile = outDir + "/output.mp4";
    std::printf("YTDLP_PROG| 25.0%%| 4.0MiB/s|00:05| 10.0MiB|downloading\n");
    std::printf("YTDLP_PROG|100.0%%| 5.0MiB/s|00:00| 10.0MiB|finished\n");
    std::printf("[Merger] Merging formats into \"%s\"\n", outFile.c_str());
    std::printf("YTDLP_DEST|%s\n", outFile.c_str());
    std::fflush(stdout);
    return 0;
}
