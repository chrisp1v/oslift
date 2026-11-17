// iOS 17's named website data stores -- +[WKWebsiteDataStore dataStoreForIdentifier:], -identifier,
// +removeDataStoreForIdentifier:completionHandler:, +fetchAllDataStoreIdentifiers: -- where WebKit
// has none of them (16.5). An app built for 17 or later asks for a store by identifier with no
// availability check: the Claude app died on the unrecognized class method.
//
// 16.5 has one persistent store, the default one, so a store asked for by any identifier is that
// store; it has no identifier, there are no others to list, and removing one succeeds with nothing
// to remove. Installed when WebKit is loaded, and only where WebKit does not have the method.
//
// WebKit is reached by name through the runtime, not linked: the pack loads into every lifted app.
// Without ARC, like the rest of the shim.
#import <Foundation/Foundation.h>
#import <objc/message.h>
#import <dlfcn.h>
#import <mach-o/dyld.h>
#import <objc/runtime.h>

static id data_store_for_identifier(id self, SEL _cmd, NSUUID *identifier) {
	(void)self; (void)_cmd; (void)identifier;
	return ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("WKWebsiteDataStore"),
	                                       sel_registerName("defaultDataStore"));
}

static id no_identifier(id self, SEL _cmd) {
	(void)self; (void)_cmd;
	return nil;
}

static void remove_data_store(id self, SEL _cmd, NSUUID *identifier, void (^handler)(NSError *)) {
	(void)self; (void)_cmd; (void)identifier;
	if (handler) {
		dispatch_async(dispatch_get_main_queue(), ^{
			handler(nil);
		});
	}
}

static void fetch_identifiers(id self, SEL _cmd, void (^handler)(NSArray *)) {
	(void)self; (void)_cmd;
	if (handler) {
		dispatch_async(dispatch_get_main_queue(), ^{
			handler(@[]);
		});
	}
}

static BOOL webkit_implements(Class cls, SEL sel) {
	Method method = class_getInstanceMethod(cls, sel);
	Dl_info info;
	return method && dladdr((const void *)method_getImplementation(method), &info) &&
	       info.dli_fname && strstr(info.dli_fname, "/WebKit");
}

static void install(Class cls, SEL sel, IMP imp, const char *types) {
	if (!webkit_implements(cls, sel)) {
		class_replaceMethod(cls, sel, imp, types);
	}
}

static void try_install(const struct mach_header *mh, intptr_t slide) {
	(void)mh; (void)slide;
	static int done;
	Class store = done ? Nil : objc_getClass("WKWebsiteDataStore");
	if (!store) {
		return;
	}
	done = 1;
	Class meta = object_getClass(store);
	install(meta, sel_registerName("dataStoreForIdentifier:"), (IMP)data_store_for_identifier, "@@:@");
	install(meta, sel_registerName("removeDataStoreForIdentifier:completionHandler:"), (IMP)remove_data_store,
	        "v@:@@?");
	install(meta, sel_registerName("fetchAllDataStoreIdentifiers:"), (IMP)fetch_identifiers, "v@:@?");
	install(store, sel_registerName("identifier"), (IMP)no_identifier, "@@:");
}

__attribute__((constructor)) static void oslift_install_webkit_data_store(void) {
	_dyld_register_func_for_add_image(try_install);
}
