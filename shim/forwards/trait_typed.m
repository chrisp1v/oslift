// UIKit's iOS 17 trait subscripts for traits of one scalar type -- `traitCollection[T.self]` and
// `traitOverrides[T.self]` where T.Value is CGFloat, Bool, Double or Int -- and
// UITraitOverrides.contains(_:) and remove(_:), where UIKit has none of its own (16.5, 15.x). The
// typed overloads return their value in a register, not through x8 as the generic one
// (trait_values.S) does, so each needs an entry of its own: answered as stubs, a CGFloat trait read
// as whatever d0 held.
//
// A collection's value comes from oslift_trait_collection_value (trait_values.m): a system trait
// from the older property of its name, an app's own trait its defaultValue. Overrides of a system
// trait go to the OsliftMutableTraits property of that name, so they are put in force as the
// others are; an app's own trait is recorded in the traits object (trait_objects.h) and read back
// from it, and travels with the receiver's overrides (trait_overrides.m), but 16.5 has nowhere to
// put it in force, so a collection still answers its defaultValue.
//
// Each accessor takes the trait's metatype, its metadata and its UITraitDefinition conformance; a
// setter takes the new value first. The collection is self in x20; an overrides value is passed by
// address in x20 (it is resilient), and holds the one OsliftMutableTraits reference. contains and
// remove take the trait as an existential metatype: its metadata and conformance.
//
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitEy12CoreGraphics7CGFloatVxmcAC0A10DefinitionRzAF5ValueRtzluig
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitEySbxmcAC0A10DefinitionRzSb5ValueRtzluig
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitEySdxmcAC0A10DefinitionRzSd5ValueRtzluig
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitEySixmcAC0A10DefinitionRzSi5ValueRtzluig
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVy12CoreGraphics7CGFloatVxmcAA0B10DefinitionRzAF5ValueRtzluig
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVy12CoreGraphics7CGFloatVxmcAA0B10DefinitionRzAF5ValueRtzluis
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySbxmcAA0B10DefinitionRzSb5ValueRtzluig
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySbxmcAA0B10DefinitionRzSb5ValueRtzluis
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySdxmcAA0B10DefinitionRzSd5ValueRtzluig
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySdxmcAA0B10DefinitionRzSd5ValueRtzluis
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySixmcAA0B10DefinitionRzSi5ValueRtzluig
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesVySixmcAA0B10DefinitionRzSi5ValueRtzluis
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesV8containsySbAA0B10Definition_pXpF
// OSLIFT_PROVIDES: _$s5UIKit16UITraitOverridesV6removeyyAA0B10Definition_pXpF
//
// Without ARC, like the rest of the shim.
#import <UIKit/UIKit.h>
#import <objc/message.h>
#import <stdint.h>
#import <string.h>

#import "../oslift_shim.h"
#import "trait_objects.h"

#define SWIFTSELF __attribute__((swift_context))

void oslift_trait_collection_value(const void *metatype, const void *T,
                                   const void *const *conformance, void *out,
                                   UITraitCollection *collection);

// The older property a system trait is read and set through -- UITraitDisplayScale's is
// displayScale -- into buf, or NULL for an app's own trait.
static const char *system_property(const void *T, char *buf, size_t size) {
	TypeNamePair name = swift_getTypeName(T, false);
	if (name.length < 8 || name.length >= size || memcmp(name.data, "UITrait", 7) != 0) {
		return NULL;
	}
	memcpy(buf, name.data + 7, name.length - 7);
	buf[name.length - 7] = 0;
	buf[0] = (char)(buf[0] - 'A' + 'a');
	return buf;
}

static OsliftMutableTraits *traits_at(void *value) {
	id object = value ? *(id *)value : nil;
	return [object isKindOfClass:[OsliftMutableTraits class]] ? object : nil;
}

static NSNumber *key_of(const void *T) {
	return @((uintptr_t)T);
}

// ---- UITraitCollection ----

#define COLLECTION(Type, name, sym)                                                            \
	SWIFTCALL Type oslift_collection_##name(const void *metatype, const void *T,               \
	                                        const void *const *conformance,                    \
	                                        UITraitCollection *collection SWIFTSELF)           \
	    __asm__(sym);                                                                          \
	SWIFTCALL Type oslift_collection_##name(const void *metatype, const void *T,               \
	                                        const void *const *conformance,                    \
	                                        UITraitCollection *collection SWIFTSELF) {         \
		uint64_t buf[4] = {0};                                                              \
		oslift_trait_collection_value(metatype, T, conformance, buf, collection);           \
		Type v;                                                                             \
		memcpy(&v, buf, sizeof(v));                                                         \
		return v;                                                                           \
	}

#define C "_$sSo17UITraitCollectionC5UIKitEy"
COLLECTION(CGFloat, cgfloat, C "12CoreGraphics7CGFloatVxmcAC0A10DefinitionRzAF5ValueRtzluig")
COLLECTION(bool, bool, C "SbxmcAC0A10DefinitionRzSb5ValueRtzluig")
COLLECTION(double, double, C "SdxmcAC0A10DefinitionRzSd5ValueRtzluig")
COLLECTION(intptr_t, int, C "SixmcAC0A10DefinitionRzSi5ValueRtzluig")
#undef C

// ---- UITraitOverrides ----

// The value an overrides holds for a trait, into out: what was set, else what its collection so
// far answers.
static void overrides_value(const void *metatype, const void *T, const void *const *conformance,
                            void *value, void *out, char kind) {
	OsliftMutableTraits *traits = traits_at(value);
	char buf[128];
	NSNumber *set = system_property(T, buf, sizeof(buf)) ? nil : [traits->_custom objectForKey:key_of(T)];
	if (set) {
		switch (kind) {
		case 'f': { CGFloat v = set.doubleValue; memcpy(out, &v, sizeof(v)); break; }
		case 'b': { bool v = set.boolValue; memcpy(out, &v, sizeof(v)); break; }
		default: { intptr_t v = set.longValue; memcpy(out, &v, sizeof(v)); break; }
		}
		return;
	}
	oslift_trait_collection_value(metatype, T, conformance, out,
	                              traits ? traits->_current
	                                     : [UITraitCollection traitCollectionWithTraitsFromCollections:@[]]);
}

static void overrides_set(const void *T, void *value, NSNumber *number) {
	OsliftMutableTraits *traits = traits_at(value);
	if (!traits) {
		return;
	}
	char buf[128];
	const char *property = system_property(T, buf, sizeof(buf));
	if (property) {
		NSString *key = @(property);
		if ([traits respondsToSelector:NSSelectorFromString(key)]) {
			[traits setValue:number forKey:key];
		}
		return;
	}
	if (!traits->_custom) {
		traits->_custom = [[NSMutableDictionary alloc] init];
	}
	[traits->_custom setObject:number forKey:key_of(T)];
}

#define OVERRIDES(Type, name, kind, getsym, setsym)                                       \
	SWIFTCALL Type oslift_overrides_get_##name(const void *metatype, const void *T,            \
	                                           const void *const *conformance,                 \
	                                           void *value SWIFTSELF) __asm__(getsym);         \
	SWIFTCALL Type oslift_overrides_get_##name(const void *metatype, const void *T,            \
	                                           const void *const *conformance,                 \
	                                           void *value SWIFTSELF) {                        \
		uint64_t buf[4] = {0};                                                              \
		overrides_value(metatype, T, conformance, value, buf, kind);                        \
		Type v;                                                                             \
		memcpy(&v, buf, sizeof(v));                                                         \
		return v;                                                                           \
	}                                                                                          \
	SWIFTCALL void oslift_overrides_set_##name(Type new_value, const void *metatype,           \
	                                           const void *T, const void *const *conformance,  \
	                                           void *value SWIFTSELF) __asm__(setsym);         \
	SWIFTCALL void oslift_overrides_set_##name(Type new_value, const void *metatype,           \
	                                           const void *T, const void *const *conformance,  \
	                                           void *value SWIFTSELF) {                        \
		(void)metatype; (void)conformance;                                                  \
		overrides_set(T, value, @(new_value));                                            \
	}

#define O "_$s5UIKit16UITraitOverridesVy"
OVERRIDES(CGFloat, cgfloat, 'f',
          O "12CoreGraphics7CGFloatVxmcAA0B10DefinitionRzAF5ValueRtzluig",
          O "12CoreGraphics7CGFloatVxmcAA0B10DefinitionRzAF5ValueRtzluis")
OVERRIDES(bool, bool, 'b', O "SbxmcAA0B10DefinitionRzSb5ValueRtzluig",
          O "SbxmcAA0B10DefinitionRzSb5ValueRtzluis")
OVERRIDES(double, double, 'f', O "SdxmcAA0B10DefinitionRzSd5ValueRtzluig",
          O "SdxmcAA0B10DefinitionRzSd5ValueRtzluis")
OVERRIDES(intptr_t, int, 'i', O "SixmcAA0B10DefinitionRzSi5ValueRtzluig",
          O "SixmcAA0B10DefinitionRzSi5ValueRtzluis")
#undef O

// contains: whether the trait was set here. For a system trait that is whether the overrides
// collection specifies it, which the older API can tell only by its value differing from an
// empty collection's.
SWIFTCALL bool oslift_overrides_contains(const void *T, const void *conformance, void *value SWIFTSELF)
    __asm__("_$s5UIKit16UITraitOverridesV8containsySbAA0B10Definition_pXpF");
SWIFTCALL bool oslift_overrides_contains(const void *T, const void *conformance,
                                         void *value SWIFTSELF) {
	(void)conformance;
	OsliftMutableTraits *traits = traits_at(value);
	if (!traits) {
		return false;
	}
	char buf[128];
	const char *property = system_property(T, buf, sizeof(buf));
	if (!property) {
		return [traits->_custom objectForKey:key_of(T)] != nil;
	}
	NSString *key = @(property);
	if (![traits->_current respondsToSelector:NSSelectorFromString(key)]) {
		return false;
	}
	UITraitCollection *empty = [UITraitCollection traitCollectionWithTraitsFromCollections:@[]];
	return ![[traits->_current valueForKey:key] isEqual:[empty valueForKey:key]];
}

// remove: an app's own trait is forgotten. A system trait stays: a collection built by layering,
// as the older API builds one, cannot have a trait taken back out of it.
SWIFTCALL void oslift_overrides_remove(const void *T, const void *conformance, void *value SWIFTSELF)
    __asm__("_$s5UIKit16UITraitOverridesV6removeyyAA0B10Definition_pXpF");
SWIFTCALL void oslift_overrides_remove(const void *T, const void *conformance,
                                       void *value SWIFTSELF) {
	(void)conformance;
	OsliftMutableTraits *traits = traits_at(value);
	if (!traits) {
		return;
	}
	char buf[128];
	const char *property = system_property(T, buf, sizeof(buf));
	if (!property) {
		[traits->_custom removeObjectForKey:key_of(T)];
	}
}
