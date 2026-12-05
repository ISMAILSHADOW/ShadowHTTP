#include <boost/url/src.hpp>

// This is only needed cause I disabled exceptions in the code.
namespace boost {

BOOST_NORETURN void throw_exception(std::exception const &e) {
    std::fprintf(stderr, "Boost fatal error: %s\n", e.what());
    std::abort();
}

BOOST_NORETURN void throw_exception(std::exception const &e, boost::source_location const &loc) {
    std::fprintf(stderr, "Boost fatal error at %s:%u (%s): %s\n", loc.file_name(), static_cast<unsigned>(loc.line()),
                 loc.function_name(), e.what());
    std::abort();
}

} // namespace boost