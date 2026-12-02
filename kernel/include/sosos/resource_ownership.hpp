#ifndef SOSOS_RESOURCE_OWNERSHIP_HPP
#define SOSOS_RESOURCE_OWNERSHIP_HPP

namespace sosos::resource_detail {
template <typename Resource, typename Release>
bool release_owned(Resource& resource, Release release) noexcept {
    if (resource == Resource{}) return true;
    const Resource owned = resource;
    if (!release(owned)) return false;
    resource = Resource{};
    return true;
}
}
#endif
