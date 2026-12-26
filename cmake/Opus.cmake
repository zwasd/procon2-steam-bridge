include(FetchContent)

# The hash is the one published in SHA256SUMS.txt next to the file.
FetchContent_Declare(opus
    URL https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz
    URL_HASH SHA256=6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1
    # Shared by every build folder, so the file is downloaded and verified once.
    DOWNLOAD_DIR ${PROJECT_SOURCE_DIR}/build/downloads
    SYSTEM
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(opus)
