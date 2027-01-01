#include <gamecoe/utils/env.hpp>
#include <cstdlib>

namespace gamecoe
{
    namespace internal
    {
        std::optional<std::string> get_env(const std::string &name)
        {
#ifdef _MSC_VER
            // MSVC rejects std::getenv under /WX
            char *buffer = nullptr;
            if (_dupenv_s(&buffer, nullptr, name.c_str()) != 0 || !buffer) return std::nullopt;
            std::string value = buffer;
            std::free(buffer);
            return value;
#else
            const char *value = std::getenv(name.c_str());
            if (!value) return std::nullopt;
            return value;
#endif
        }
    } // namespace internal
} // namespace gamecoe
