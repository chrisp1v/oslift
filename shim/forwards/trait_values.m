// The value of a trait in a trait collection, for UITraitCollection's iOS 17 subscript
// (trait_values.S): `traitCollection[UITraitUserInterfaceStyle.self]`, or an app's own trait.
//
// A system trait is one of the properties every supported OS has, so its value is read from the
// collection's property of that name -- the trait type is told apart by its name, since on these
// OSes it is the layer's stand-in, whose conformance has no real witnesses. An app's own trait has
// no storage before 17: nothing on 16.5 can have set it, so its value is its own defaultValue,
// asked of the app's conformance (whose witness table the runtime laid out against the layer's
// UITraitDefinition descriptor, so the witness's slot is found from that descriptor). A system
// trait 16.5 has no property for answers zero, as UIKit's default for each of them is.
// OSLIFT_TRACE_TRAITS=1 logs each trait asked for and how it was answered.
//
// Without ARC, like the rest of the shim.
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#import <objc/message.h>
#import <stdint.h>
#import <string.h>

#import "../oslift_shim.h"

void oslift_call_static_getter(const void *witness, void *out, const void *Self,
                               const void *conformance);

enum kind { INTEGER, FLOAT, OBJECT };

static const struct {
	const char *type;
	const char *property;
	enum kind kind;
} system_traits[] = {
    {"UITraitUserInterfaceIdiom", "userInterfaceIdiom", INTEGER},
    {"UITraitUserInterfaceStyle", "userInterfaceStyle", INTEGER},
    {"UITraitLayoutDirection", "layoutDirection", INTEGER},
    {"UITraitDisplayScale", "displayScale", FLOAT},
    {"UITraitHorizontalSizeClass", "horizontalSizeClass", INTEGER},
    {"UITraitVerticalSizeClass", "verticalSizeClass", INTEGER},
    {"UITraitForceTouchCapability", "forceTouchCapability", INTEGER},
    {"UITraitPreferredContentSizeCategory", "preferredContentSizeCategory", OBJECT},
    {"UITraitDisplayGamut", "displayGamut", INTEGER},
    {"UITraitAccessibilityContrast", "accessibilityContrast", INTEGER},
    {"UITraitUserInterfaceLevel", "userInterfaceLevel", INTEGER},
    {"UITraitLegibilityWeight", "legibilityWeight", INTEGER},
    {"UITraitActiveAppearance", "activeAppearance", INTEGER},
};

static int tracing(void) {
	static int on = -1;
	if (on < 0) {
		const char *v = getenv("OSLIFT_TRACE_TRAITS");
		on = v && v[0] == '1';
	}
	return on;
}

// The unqualified name of a type, into buf.
static const char *type_name(const void *type, char *buf, size_t size) {
	TypeNamePair name = swift_getTypeName(type, true);
	size_t n = name.length < size - 1 ? name.length : size - 1;
	memcpy(buf, name.data, n);
	buf[n] = 0;
	const char *dot = strrchr(buf, '.');
	return dot ? dot + 1 : buf;
}

// The witness table slot of UITraitDefinition's defaultValue: one past the requirement's index in
// the protocol descriptor the conformance was laid out against.
static long default_value_slot(void) {
	static long slot = -2;
	if (slot != -2) {
		return slot;
	}
	slot = -1;
	const uint8_t *protocol = dlsym(RTLD_DEFAULT, "$s5UIKit17UITraitDefinitionMp");
	const uint8_t *requirement =
	    dlsym(RTLD_DEFAULT, "$s5UIKit17UITraitDefinitionP12defaultValue0E0QzvgZTq");
	if (protocol && requirement) {
		uint32_t in_signature, count;
		memcpy(&in_signature, protocol + 12, 4);
		memcpy(&count, protocol + 16, 4);
		const uint8_t *requirements = protocol + 24 + 12 * (size_t)in_signature;
		long index = (requirement - requirements) / 8;
		if (index >= 0 && index < (long)count) {
			slot = 1 + index;
		}
	}
	return slot;
}

__attribute__((visibility("default"))) void
oslift_trait_collection_value(const void *metatype, const void *T, const void *const *conformance,
                              void *out, UITraitCollection *collection) {
	(void)metatype;
	char buf[256];
	const char *name = type_name(T, buf, sizeof(buf));
	for (size_t i = 0; i < sizeof(system_traits) / sizeof(system_traits[0]); i++) {
		if (strcmp(name, system_traits[i].type) != 0) {
			continue;
		}
		SEL sel = sel_registerName(system_traits[i].property);
		BOOL has = [collection respondsToSelector:sel];
		switch (system_traits[i].kind) {
		case INTEGER: {
			NSInteger v = has ? ((NSInteger (*)(id, SEL))objc_msgSend)(collection, sel) : 0;
			memcpy(out, &v, sizeof(v));
			break;
		}
		case FLOAT: {
			CGFloat v = has ? ((CGFloat (*)(id, SEL))objc_msgSend)(collection, sel) : 0;
			memcpy(out, &v, sizeof(v));
			break;
		}
		case OBJECT: {
			id v = has ? [((id (*)(id, SEL))objc_msgSend)(collection, sel) retain] : nil;
			memcpy(out, &v, sizeof(v));
			break;
		}
		}
		if (tracing()) {
			fprintf(stderr, "[oslift] trait %s: from -%s\n", name, system_traits[i].property);
		}
		return;
	}
	long slot = default_value_slot();
	if (strncmp(name, "UITrait", 7) != 0 && slot > 0 && conformance && conformance[slot]) {
		oslift_call_static_getter(conformance[slot], out, T, conformance);
		if (tracing()) {
			fprintf(stderr, "[oslift] trait %s: the app's own, its defaultValue\n", name);
		}
		return;
	}
	memset(out, 0, sizeof(void *));
	fprintf(stderr, "[oslift] trait %s: no value on this OS, answered with zero\n", name);
}
