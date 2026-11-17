// The private API the two tweaks and the Settings pane hook or send to (the pane's own
// Preferences classes come from theos's headers), declared as iOS 15.0 (19A346), 16.5 (20F66) and
// 17.0 (21A329) all declare it. Every class and selector here was class-dumped with ipsw from
// those three shared caches -- and, for MIBundle on 15.0, from /usr/libexec/installd, since
// InstalledContentLibrary is not a framework there yet -- and is present with these types in all
// three, but for MIExtensionKitBundle, which says below why it is looked up first. That is what
// the package's firmware floor rests on, so nothing else here needs a runtime check. The classes
// are reached with %c() and never by symbol, so none of this is a load-time dependency on a
// private framework.
#import <Foundation/Foundation.h>

// InstalledContentLibrary on 16.5 and 17.0, installd itself on 15.0. Hooked in installd.
@interface MIBundle : NSObject
- (NSString *)identifier;
- (NSString *)minimumOSVersion;
// Hooked: the MinimumOSVersion gate. Not overridden by MIExecutableBundle on any of the three.
- (BOOL)isApplicableToCurrentOSVersionWithError:(NSError **)error;
@end

// An ExtensionKit extension (Extensions/*.appex), InstalledContentLibrary on 16.5 and 17.0, with
// these two selectors in both (class-dumped); declared from MIBundle, which it inherits from
// through MIAppExtensionBundle. Hooked in installd: validateBundleMetadataWithError: refuses an
// extension point this OS has no entry for. Not checked on 15.0, whose installd keeps these
// classes in its own binary, so it is looked up with %c() and hooked only where it exists.
@interface MIExtensionKitBundle : MIBundle
- (NSString *)extensionPointIdentifier;
- (BOOL)validateBundleMetadataWithError:(NSError **)error;
@end

// CoreServices. bundleURL is LSBundleProxy's and localizedName LSResourceProxy's, inherited.
@interface LSApplicationProxy : NSObject
+ (instancetype)applicationProxyForIdentifier:(NSString *)identifier;
@property (readonly, nonatomic) NSURL *bundleURL;
@property (readonly, nonatomic) NSNumber *itemID;
@property (readonly, nonatomic) NSString *localizedName;
@end

@interface LSApplicationWorkspace : NSObject
+ (instancetype)defaultWorkspace;
- (NSArray<LSApplicationProxy *> *)allInstalledApplications;
@end

// RunningBoardServices.
@interface RBSProcessIdentity : NSObject
- (BOOL)isEmbeddedApplication;
- (NSString *)embeddedApplicationIdentifier;
// An app extension (.appex). Present with isExtension in all three caches; it is what the
// extension overlay hook keys on. xpcServiceIdentifier is the extension's bundle identifier.
- (BOOL)isExtension;
- (NSString *)xpcServiceIdentifier;
@end

// Hooked in SpringBoard and runningboardd.
@interface RBSLaunchContext : NSObject
- (RBSProcessIdentity *)identity;
- (NSString *)executablePath;
// Hooked: launchd opens these for the job.
- (NSString *)standardErrorPath;
- (NSString *)standardOutputPath;
// Hooked: bit 0 asks launchd for WaitForDebugger. On all three OSes RBLaunchdJobManager also
// reads bit 2 as "launch only to build the dyld closure"; see envhook.x.
- (unsigned long long)executionOptions;
// Hooked: what RBLaunchdJobManager makes the job's EnvironmentVariables of, on 15.0 and 17.0 alike
// (-environment is not read there). FrontBoard's execution context reaches it only for a launch
// FrontBoard makes.
- (NSDictionary *)_additionalEnvironment;
// Hooked: the overlay RBLaunchdJobManager submits an app extension's job with. Its
// XPCService.EnvironmentVariables becomes the extension process's environment, through
// -[RBLaunchdInterface instancePropertiesFromOverlay:] and launchd's createInstance (verified in
// the 15.0, 16.5 and 17.0 _createAndSubmitExtensionJob:UUID:error:); its XPCService.ProgramArguments
// name the extension's own executable. The extension launch path reads neither executionOptions nor
// _additionalEnvironment, so this is where a lifted extension's DYLD_* go.
- (NSDictionary *)extensionOverlay;
- (NSString *)_overrideExecutablePath;
@end

// FrontBoard. Hooked in SpringBoard; FBMutableProcessExecutionContext, the subclass FrontBoard
// actually fills in, overrides neither setter on any of the three.
@interface FBProcessExecutionContext : NSObject
- (RBSProcessIdentity *)identity;
// Hooked: the one call every launch makes.
- (void)setIdentity:(RBSProcessIdentity *)identity;
- (NSDictionary *)environment;
// Hooked.
- (void)setEnvironment:(NSDictionary *)environment;
- (void)setWatchdogExtension:(double)seconds;
@end
