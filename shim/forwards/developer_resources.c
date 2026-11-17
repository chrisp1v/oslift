// ImageResource(name:bundle:) and ColorResource(name:bundle:), the iOS 17 asset-catalog resources
// Xcode generates a static property for per asset. 16.5 has no DeveloperToolsSupport, so the layer
// writes both types as stand-ins, laid out as tools/mkshim.py's CHOSEN_LAYOUTS says -- the name,
// a String in two words, then the bundle -- and these make one: the result goes through x8, as a
// resilient struct's does and as C returns a struct this size, and the arguments arrive owned
// (+1), so they are stored as they come. developer_resources.swift reads them back. Where an OS
// has the framework the layer re-exports its own and these are never reached.
//
// OSLIFT_PROVIDES: _$s21DeveloperToolsSupport13ImageResourceV4name6bundleACSS_So8NSBundleCtcfC
// OSLIFT_PROVIDES: _$s21DeveloperToolsSupport13ColorResourceV4name6bundleACSS_So8NSBundleCtcfC
#include <stdint.h>

struct oslift_resource {
	uint64_t name[2];
	void *bundle;
};

__attribute__((visibility("default"))) struct oslift_resource
oslift_image_resource_init(uint64_t name0, uint64_t name1, void *bundle)
    __asm__("_$s21DeveloperToolsSupport13ImageResourceV4name6bundleACSS_So8NSBundleCtcfC");

__attribute__((visibility("default"))) struct oslift_resource
oslift_color_resource_init(uint64_t name0, uint64_t name1, void *bundle)
    __asm__("_$s21DeveloperToolsSupport13ColorResourceV4name6bundleACSS_So8NSBundleCtcfC");

struct oslift_resource oslift_image_resource_init(uint64_t name0, uint64_t name1, void *bundle) {
	return (struct oslift_resource){{name0, name1}, bundle};
}

struct oslift_resource oslift_color_resource_init(uint64_t name0, uint64_t name1, void *bundle) {
	return (struct oslift_resource){{name0, name1}, bundle};
}
