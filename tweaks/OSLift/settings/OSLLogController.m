#import "OSLLogController.h"

#import "OSLReports.h"
#include "oslift_layer.h"

// The last 64 KiB. The root daemon creates the log with fopen, which under the usual umask of 022
// leaves it readable by mobile; if it is not, the page says so rather than showing nothing.
#define OSL_LOG_TAIL_BYTES (64 * 1024)

@implementation OSLLogController {
	UITextView *_textView;
}

- (void)loadView {
	_textView = [[UITextView alloc] init];
	_textView.editable = NO;
	_textView.alwaysBounceVertical = YES;
	_textView.font = [UIFont monospacedSystemFontOfSize:11 weight:UIFontWeightRegular];
	_textView.textContainerInset = UIEdgeInsetsMake(12, 8, 12, 8);
	self.view = _textView;
}

- (void)viewDidLoad {
	[super viewDidLoad];
	self.title = @"Daemon Log";
	self.navigationItem.rightBarButtonItem =
	    [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemRefresh
	                                                  target:self
	                                                  action:@selector(reloadLog)];
	[self reloadLog];
}

- (void)viewDidAppear:(BOOL)animated {
	[super viewDidAppear:animated];
	[self scrollToEnd];
}

- (void)reloadLog {
	_textView.text = OSLLogTail(OSLIFT_LIFTD_LOG, OSL_LOG_TAIL_BYTES);
	[self scrollToEnd];
}

// The newest lines are the ones that matter, and they are at the end.
- (void)scrollToEnd {
	[_textView layoutIfNeeded];
	[_textView scrollRangeToVisible:NSMakeRange(_textView.text.length, 0)];
}

@end
