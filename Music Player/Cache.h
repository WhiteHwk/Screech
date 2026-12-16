#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include "Track.h"

struct CacheEntry
{
    std::uintmax_t size = 0;    // file size in bytes
    long long stamp = 0;        // last-modified number
    Track track;                // the tags
};

using TrackCache = std::unordered_map<std::string, CacheEntry>;   // key = the file's path as UTF-8 text

TrackCache loadCache();                       // empty if there is no file or it is unreadable
void saveCache(const TrackCache& cache);