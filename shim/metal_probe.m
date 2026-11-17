// Builds a pipeline out of every function in a .metallib and reports what the compiler said.
//
// Enabled by OSLIFT_METAL_PROBE=<path to a .metallib>, and run from the shim's Metal hook as soon
// as the app makes a device. Metal refuses to make a device in a command-line tool on this OS, so
// a standalone probe cannot ask these questions; in here the app's own device is already there,
// and it answers them without a document being opened.
//
// Without ARC, like the rest of the shim, so every new-family result is autoreleased where it is
// made and each library is probed inside a pool of its own: otherwise walking a directory keeps
// every library, function and pipeline state it built for the life of the app.
#import <Metal/Metal.h>

#include "oslift_shim.h"

#include <stdio.h>

static const char *oslift_stage(MTLFunctionType type) {
	switch (type) {
	case MTLFunctionTypeVertex:
		return "vertex";
	case MTLFunctionTypeFragment:
		return "fragment";
	case MTLFunctionTypeKernel:
		return "kernel";
	default:
		return "other";
	}
}

// What the app looks a shader argument up by name in. An argument that is a struct carries its
// member names, and the renderer asks for "position" and "bounds" among them, so a library whose
// reflection did not survive the rebuild shows an argument with no members rather than an error.
static void oslift_report_arguments(id<MTLFunction> function, NSArray *arguments) {
	NSMutableArray<NSString *> *described = [NSMutableArray array];
	for (MTLArgument *argument in arguments) {
		NSMutableString *line = [NSMutableString stringWithString:argument.name ?: @"(unnamed)"];
		if (argument.type == MTLArgumentTypeBuffer &&
		    argument.bufferDataType == MTLDataTypeStruct) {
			NSMutableArray<NSString *> *members = [NSMutableArray array];
			for (MTLStructMember *member in argument.bufferStructType.members) {
				[members addObject:member.name ?: @"(unnamed)"];
			}
			[line appendFormat:@"{%@}", [members componentsJoinedByString:@","]];
		}
		[described addObject:line];
	}
	fprintf(stderr, "[oslift]   %s: %lu argument(s)%s%s\n", function.name.UTF8String,
	        (unsigned long)described.count, described.count ? ": " : "",
	        described.count ? [described componentsJoinedByString:@" "].UTF8String : "");
}

static void oslift_probe_one(id<MTLDevice> device, const char *path) {
	NSError *error = nil;
	id<MTLLibrary> library = [[device newLibraryWithURL:[NSURL fileURLWithPath:@(path)]
	                                              error:&error] autorelease];
	if (!library) {
		fprintf(stderr, "[oslift] probe %s: library failed: %s\n", path,
		        error.localizedDescription.UTF8String);
		fflush(stderr);
		return;
	}
	NSArray<NSString *> *names =
	    [library.functionNames sortedArrayUsingSelector:@selector(compare:)];
	fprintf(stderr, "[oslift] probe %s: %lu function(s)\n", path, (unsigned long)names.count);

	// A render pipeline needs both stages, so each fragment is paired with the first vertex
	// function in the library. The pairing is not what is being tested -- whether the compiler
	// accepts the module is.
	id<MTLFunction> any_vertex = nil;
	NSMutableArray<id<MTLFunction>> *functions = [NSMutableArray array];
	for (NSString *name in names) {
		id<MTLFunction> function = [[library newFunctionWithName:name] autorelease];
		if (!function) {
			continue;
		}
		// A function with constants has to be specialized first, and Metal's validation layer
		// asserts rather than returning an error if one is used unspecialized -- which aborts the
		// app, so the probe would take the process down instead of reporting anything.
		if (function.functionConstantsDictionary.count) {
			fprintf(stderr, "[oslift]   %s needs function constants, not probed\n",
			        name.UTF8String);
			continue;
		}
		// The other stages -- visible, intersection, mesh, object, tile -- would fall into the
		// render pipeline below as neither of its two functions, and the vertex function it was
		// built from would be reported as theirs.
		MTLFunctionType type = function.functionType;
		if (type != MTLFunctionTypeVertex && type != MTLFunctionTypeFragment &&
		    type != MTLFunctionTypeKernel) {
			fprintf(stderr, "[oslift]   %s is no vertex, fragment or kernel function (type %lu), "
			                "not probed\n",
			        name.UTF8String, (unsigned long)type);
			continue;
		}
		[functions addObject:function];
		if (!any_vertex && type == MTLFunctionTypeVertex) {
			any_vertex = function;
		}
	}

	// Reported before any pipeline is built: a compiler error takes the process down, and this is
	// what the app actually reads to configure a vertex descriptor.
	for (id<MTLFunction> function in functions) {
		if (function.functionType != MTLFunctionTypeVertex) {
			continue;
		}
		NSMutableArray<NSString *> *named = [NSMutableArray array];
		for (MTLVertexAttribute *attribute in function.vertexAttributes) {
			[named addObject:attribute.name ?: @"(unnamed)"];
		}
		fprintf(stderr, "[oslift]   %s: %lu attribute(s)%s%s\n", function.name.UTF8String,
		        (unsigned long)named.count, named.count ? ": " : "",
		        named.count ? [named componentsJoinedByString:@", "].UTF8String : "");
	}

	int built = 0, failed = 0;
	for (id<MTLFunction> function in functions) {
		NSError *problem = nil;
		MTLRenderPipelineReflection *reflection = nil;
		id state = nil;
		if (function.functionType == MTLFunctionTypeKernel) {
			state = [[device newComputePipelineStateWithFunction:function
			                                               error:&problem] autorelease];
		} else {
			MTLRenderPipelineDescriptor *d = [[MTLRenderPipelineDescriptor new] autorelease];
			d.vertexFunction =
			    function.functionType == MTLFunctionTypeVertex ? function : any_vertex;
			d.fragmentFunction =
			    function.functionType == MTLFunctionTypeFragment ? function : nil;
			d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
			if (!d.vertexFunction) {
				continue;
			}
			// Argument and buffer type info, spelled numerically because the names for these
			// moved in a later SDK than this builds against.
			state = [[device newRenderPipelineStateWithDescriptor:d
			                                             options:(MTLPipelineOption)(1 | 2)
			                                          reflection:&reflection
			                                               error:&problem] autorelease];
		}
		// The error counts only when nothing was built, and a refusal that gives none is still one.
		if (state) {
			problem = nil;
		} else if (!problem) {
			problem = [NSError errorWithDomain:@"oslift" code:0 userInfo:nil];
		}
		// Pairing an arbitrary vertex function with a fragment that wants different inputs is this
		// probe's doing, not the library's, so it is not counted as a failure.
		NSString *why = problem.localizedDescription;
		if (problem && [why containsString:@"mismatching vertex shader output"]) {
			continue;
		}
		if (problem) {
			failed++;
			fprintf(stderr, "[oslift]   %s (%s) FAILED: %s\n", function.name.UTF8String,
			        oslift_stage(function.functionType), why.UTF8String);
		} else {
			built++;
			if (reflection && function.functionType == MTLFunctionTypeVertex) {
				oslift_report_arguments(function, reflection.vertexArguments);
			}
		}
	}
	fprintf(stderr, "[oslift] probe %s: %d pipeline(s) built, %d failed\n", path, built, failed);
	fflush(stderr);
}

// A directory is walked for every .metallib under it, so one launch answers for the whole set
// rather than one library per launch.
void oslift_metal_probe(id device_object, const char *path) {
	id<MTLDevice> device = (id<MTLDevice>)device_object;
	NSFileManager *files = NSFileManager.defaultManager;
	BOOL directory = NO;
	if (![files fileExistsAtPath:@(path) isDirectory:&directory]) {
		fprintf(stderr, "[oslift] probe %s: no such file\n", path);
		fflush(stderr);
		return;
	}
	if (!directory) {
		@autoreleasepool {
			oslift_probe_one(device, path);
		}
		return;
	}
	NSArray<NSString *> *found =
	    [[files subpathsOfDirectoryAtPath:@(path) error:NULL]
	        sortedArrayUsingSelector:@selector(compare:)];
	for (NSString *sub in found) {
		if (![sub.pathExtension isEqualToString:@"metallib"]) {
			continue;
		}
		@autoreleasepool {
			oslift_probe_one(device, [[@(path) stringByAppendingPathComponent:sub] UTF8String]);
		}
	}
}
