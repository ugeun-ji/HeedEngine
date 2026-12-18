#include "Platform/File.h"

#include <fstream>
#include <sstream>

namespace heed
{

bool ReadTextFile(const char* Path, std::string& Out)
{
    std::ifstream File(Path, std::ios::binary);
    if (!File)
    {
        return false;
    }

    std::stringstream Stream;
    Stream << File.rdbuf();
    Out = Stream.str();

    return true;
}

} // namespace heed
