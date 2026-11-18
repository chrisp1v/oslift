// SwiftUI's iOS 17 and later view modifiers, and the value types they take, where SwiftUI has none
// (16.5). As stubs these answered a zeroed opaque view, which a body built on any of them crashed
// reading -- the Claude app on animation(_:body:) once its chat list appeared.
//
// Each one does what 16.5 can do of it, in 16.5's own API, and nothing it cannot:
//
// - onChange(of:initial:_:) both forms, over onChange(of:perform:) and onAppear, the old value
//   captured as the action is made;
// - navigationDestination(item:) over navigationDestination(isPresented:), popover's newer forms
//   over popover(isPresented:attachmentAnchor:arrowEdge:), searchable(text:isPresented:...)
//   over searchable(text:placement:prompt:), safeAreaBar over safeAreaInset,
//   toolbarTitleDisplayMode over navigationBarTitleDisplayMode, toolbarVisibility and
//   toolbarBackgroundVisibility over toolbar(_:for:) and toolbarBackground(_:for:),
//   onTapGesture(count:coordinateSpace:) over its CoordinateSpace form, coordinateSpace(_:) over
//   coordinateSpace(name:);
// - safeAreaPadding (SafeAreaPaddingModifier) and contentMargins as clear safe-area insets, which a
//   scroll view insets its content by as 17's margins do;
// - containerRelativeFrame as a frame filling its proposal along the axes asked for;
// - animation(_:body:) as the body over the content with the animation applied to it,
//   keyframeAnimator as its content at the initial value, sensoryFeedback as a UIKit haptic;
// - the accessibility forms with isEnabled as the older ones when enabled;
// - and the rest -- scroll targets and anchors, scroll positions, transitions, glass, toolbar and
//   search behaviours, hover effects -- as the view unchanged.
//
// The value types the app makes and passes are real types of this module published under
// SwiftUI's names; a protocol constraint 16.5 has no protocol for is left out of the function,
// whose witness table, passed last, goes unread. Each function's opaque result is published under
// SwiftUI's name (OSLIFT_ALIAS lines are written by tools/forward_aliases.py). Where the OS has
// these the layer re-exports its own.
//
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV11FlexibilityVMn _$s7SwiftUI15SensoryFeedbackV11FlexibilityVMn
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV11FlexibilityVMa _$s7SwiftUI15SensoryFeedbackV11FlexibilityVMa
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV11FlexibilityVN _$s7SwiftUI15SensoryFeedbackV11FlexibilityVN
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV6WeightVMn _$s7SwiftUI15SensoryFeedbackV6WeightVMn
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV6WeightVMa _$s7SwiftUI15SensoryFeedbackV6WeightVMa
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackV6WeightVN _$s7SwiftUI15SensoryFeedbackV6WeightVN
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackVMn _$s7SwiftUI15SensoryFeedbackVMn
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackVMa _$s7SwiftUI15SensoryFeedbackVMa
// OSLIFT_ALIAS: _$s14osliftforwards21OsliftSensoryFeedbackVN _$s7SwiftUI15SensoryFeedbackVN
// OSLIFT_ALIAS: _$s14osliftforwards22OsliftScrollAnchorRoleVMn _$s7SwiftUI16ScrollAnchorRoleVMn
// OSLIFT_ALIAS: _$s14osliftforwards22OsliftScrollAnchorRoleVMa _$s7SwiftUI16ScrollAnchorRoleVMa
// OSLIFT_ALIAS: _$s14osliftforwards22OsliftScrollAnchorRoleVN _$s7SwiftUI16ScrollAnchorRoleVN
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftContentMarginPlacementVMn _$s7SwiftUI22ContentMarginPlacementVMn
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftContentMarginPlacementVMa _$s7SwiftUI22ContentMarginPlacementVMa
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftContentMarginPlacementVN _$s7SwiftUI22ContentMarginPlacementVN
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftPlaceholderContentViewVMn _$s7SwiftUI22PlaceholderContentViewVMn
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftPlaceholderContentViewVMa _$s7SwiftUI22PlaceholderContentViewVMa
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftSafeAreaPaddingModifierVMn _$s7SwiftUI23SafeAreaPaddingModifierVMn
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftSafeAreaPaddingModifierVMa _$s7SwiftUI23SafeAreaPaddingModifierVMa
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftSafeAreaPaddingModifierVN _$s7SwiftUI23SafeAreaPaddingModifierVN
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftToolbarTitleDisplayModeVMn _$s7SwiftUI23ToolbarTitleDisplayModeVMn
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftToolbarTitleDisplayModeVMa _$s7SwiftUI23ToolbarTitleDisplayModeVMa
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftToolbarTitleDisplayModeVN _$s7SwiftUI23ToolbarTitleDisplayModeVN
// OSLIFT_ALIAS: _$s14osliftforwards28OsliftPlaceholderContentViewVyxG7SwiftUI0E0AAMc _$s7SwiftUI22PlaceholderContentViewVyxGAA0E0AAMc
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftSafeAreaPaddingModifierV7SwiftUI04ViewF0AAMc _$s7SwiftUI23SafeAreaPaddingModifierVAA04ViewF0AAMc
// OSLIFT_ALIASES_BEGIN
// OSLIFT_PROVIDES: _$s7SwiftUI22ContentMarginPlacementV9automaticACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI22ContentMarginPlacementV06scrollC0ACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI22ContentMarginPlacementV16scrollIndicatorsACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI16ScrollAnchorRoleV13initialOffsetACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI16ScrollAnchorRoleV11sizeChangesACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI16ScrollAnchorRoleV9alignmentACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI23ToolbarTitleDisplayModeV9automaticACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI23ToolbarTitleDisplayModeV6inlineACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI23ToolbarTitleDisplayModeV5largeACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI23ToolbarTitleDisplayModeV11inlineLargeACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6WeightV5lightAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6WeightV6mediumAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6WeightV5heavyAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV11FlexibilityV5rigidAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV11FlexibilityV4softAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV11FlexibilityV5solidAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV9selectionACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV7successACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV7warningACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV5errorACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6impactACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6impact6weight9intensityA2C6WeightV_SdtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI15SensoryFeedbackV6impact11flexibility9intensityA2C11FlexibilityV_SdtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___SbyyctSQRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE15osliftOnChange02of7initial_Qrqd___SbyyctSQRd__lFQOMQ _$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___SbyyctSQRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___Sbyqd___qd__tctSQRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE15osliftOnChange22of7initial_Qrqd___Sbyqd___qd__tctSQRd__lFQOMQ _$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___Sbyqd___qd__tctSQRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE9animation_4bodyQrAA9AnimationVSg_qd__AA018PlaceholderContentC0VyxGXEtAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE19osliftAnimationBody_4bodyQrAA0F0VSg_qd__AD024OsliftPlaceholderContentC0VyxGXEtAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE9animation_4bodyQrAA9AnimationVSg_qd__AA018PlaceholderContentC0VyxGXEtAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18accessibilityLabel7contentQrqd__AA018PlaceholderContentC0VyxGXE_tAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE31osliftAccessibilityLabelContent7contentQrqd__AD017OsliftPlaceholderhC0VyxGXE_tAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE18accessibilityLabel7contentQrqd__AA018PlaceholderContentC0VyxGXE_tAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue9repeating7content9keyframesQrqd___Sbqd_0_AA018PlaceholderContentC0VyxG_qd__tYbcqd_1_qd__ct0G0Qyd_1_Rsd__AaBRd_0_AA9KeyframesRd_1_r1_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE31osliftKeyframeAnimatorRepeating12initialValue9repeating7content9keyframesQrqd___Sbqd_0_AD024OsliftPlaceholderContentC0VyxG_qd__tcqd_1_qd__ctAaBRd_0_r1_lFQOMQ _$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue9repeating7content9keyframesQrqd___Sbqd_0_AA018PlaceholderContentC0VyxG_qd__tYbcqd_1_qd__ct0G0Qyd_1_Rsd__AaBRd_0_AA9KeyframesRd_1_r1_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue7trigger7content9keyframesQrqd___qd_0_qd_1_AA018PlaceholderContentC0VyxG_qd__tYbcqd_2_qd__ct0G0Qyd_2_Rsd__SQRd_0_AaBRd_1_AA9KeyframesRd_2_r2_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE29osliftKeyframeAnimatorTrigger12initialValue7trigger7content9keyframesQrqd___qd_0_qd_1_AD024OsliftPlaceholderContentC0VyxG_qd__tcqd_2_qd__ctSQRd_0_AaBRd_1_r2_lFQOMQ _$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue7trigger7content9keyframesQrqd___qd_0_qd_1_AA018PlaceholderContentC0VyxG_qd__tYbcqd_2_qd__ct0G0Qyd_2_Rsd__SQRd_0_AaBRd_1_AA9KeyframesRd_2_r2_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE15sensoryFeedback7trigger_Qrqd___AA07SensoryE0VSgqd___qd__tctSQRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE21osliftSensoryFeedback7trigger_Qrqd___AD06OsliftfG0VSgqd___qd__tctSQRd__lFQOMQ _$s7SwiftUI4ViewPAAE15sensoryFeedback7trigger_Qrqd___AA07SensoryE0VSgqd___qd__tctSQRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgAA22ContentMarginPlacementVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftContentMarginsLength__3forQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgAD06OsliftF15MarginPlacementVtFQOMQ _$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgAA22ContentMarginPlacementVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_AA0G6InsetsVAA22ContentMarginPlacementVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftContentMarginsInsets__3forQrAA4EdgeO3SetV_AA0jH0VAD06OsliftF15MarginPlacementVtFQOMQ _$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_AA0G6InsetsVAA22ContentMarginPlacementVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE21navigationDestination4item11destinationQrAA7BindingVyqd__SgG_qd_0_qd__ctSHRd__AaBRd_0_r0_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE31osliftNavigationDestinationItem4item11destinationQrAA7BindingVyqd__SgG_qd_0_qd__ctSHRd__AaBRd_0_r0_lFQOMQ _$s7SwiftUI4ViewPAAE21navigationDestination4item11destinationQrAA7BindingVyqd__SgG_qd_0_qd__ctSHRd__AaBRd_0_r0_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE7popover11isPresented16attachmentAnchor7contentQrAA7BindingVySbG_AA017PopoverAttachmentH0Oqd__yctAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE13osliftPopover11isPresented16attachmentAnchor7contentQrAA7BindingVySbG_AA0f10AttachmentJ0Oqd__yctAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE7popover11isPresented16attachmentAnchor7contentQrAA7BindingVySbG_AA017PopoverAttachmentH0Oqd__yctAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE7popover4item16attachmentAnchor7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentG0Oqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE17osliftPopoverItem4item16attachmentAnchor7contentQrAA7BindingVyqd__SgG_AA0f10AttachmentJ0Oqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lFQOMQ _$s7SwiftUI4ViewPAAE7popover4item16attachmentAnchor7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentG0Oqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11popoverCore11isPresented16attachmentAnchor10arrowEdges0F10Detachable7contentQrAA7BindingVySbG_AA017PopoverAttachmentI0OAA4EdgeO3SetVSgSbqd__yctAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE17osliftPopoverCore11isPresented16attachmentAnchor10arrowEdges0H10Detachable7contentQrAA7BindingVySbG_AA0f10AttachmentK0OAA4EdgeO3SetVSgSbqd__yctAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE11popoverCore11isPresented16attachmentAnchor10arrowEdges0F10Detachable7contentQrAA7BindingVySbG_AA017PopoverAttachmentI0OAA4EdgeO3SetVSgSbqd__yctAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11popoverCore4item16attachmentAnchor10arrowEdges7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentH0OAA4EdgeO3SetVSgqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE21osliftPopoverCoreItem4item16attachmentAnchor10arrowEdges7contentQrAA7BindingVyqd__SgG_AA0f10AttachmentK0OAA4EdgeO3SetVSgqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lFQOMQ _$s7SwiftUI4ViewPAAE11popoverCore4item16attachmentAnchor10arrowEdges7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentH0OAA4EdgeO3SetVSgqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE10searchable4text11isPresented9placement6promptQrAA7BindingVySSG_AJySbGAA20SearchFieldPlacementVAA4TextVSgtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftSearchablePresented4text02isG09placement6promptQrAA7BindingVySSG_AKySbGAA20SearchFieldPlacementVAA4TextVSgtFQOMQ _$s7SwiftUI4ViewPAAE10searchable4text11isPresented9placement6promptQrAA7BindingVySSG_AJySbGAA20SearchFieldPlacementVAA4TextVSgtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11safeAreaBar4edge9alignment7spacing7contentQrAA12VerticalEdgeO_AA19HorizontalAlignmentV12CoreGraphics7CGFloatVSgqd__yXEtAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE17osliftSafeAreaBar4edge9alignment7spacing7contentQrAA12VerticalEdgeO_AA19HorizontalAlignmentV12CoreGraphics7CGFloatVSgqd__yXEtAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE11safeAreaBar4edge9alignment7spacing7contentQrAA12VerticalEdgeO_AA19HorizontalAlignmentV12CoreGraphics7CGFloatVSgqd__yXEtAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE23toolbarTitleDisplayModeyQrAA07ToolbarefG0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE29osliftToolbarTitleDisplayModeyQrAD06OsliftfghI0VFQOMQ _$s7SwiftUI4ViewPAAE23toolbarTitleDisplayModeyQrAA07ToolbarefG0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE17toolbarVisibility_3forQrAA0E0O_AA16ToolbarPlacementVdtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE23osliftToolbarVisibility_3forQrAA0G0O_AA0F9PlacementVdtFQOMQ _$s7SwiftUI4ViewPAAE17toolbarVisibility_3forQrAA0E0O_AA16ToolbarPlacementVdtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE27toolbarBackgroundVisibility_3forQrAA0F0O_AA16ToolbarPlacementVdtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE33osliftToolbarBackgroundVisibility_3forQrAA0H0O_AA0F9PlacementVdtFQOMQ _$s7SwiftUI4ViewPAAE27toolbarBackgroundVisibility_3forQrAA0F0O_AA16ToolbarPlacementVdtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE12onTapGesture5count15coordinateSpace7performQrSi_qd__ySo7CGPointVctAA010CoordinateI8ProtocolRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE23osliftOnTapGestureSpace5count010coordinateI07performQrSi_qd__ySo7CGPointVctlFQOMQ _$s7SwiftUI4ViewPAAE12onTapGesture5count15coordinateSpace7performQrSi_qd__ySo7CGPointVctAA010CoordinateI8ProtocolRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE15coordinateSpaceyQrAA015NamedCoordinateE0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftCoordinateSpaceNamedyQrAD06OslifthG9ParameterVFQOMQ _$s7SwiftUI4ViewPAAE15coordinateSpaceyQrAA015NamedCoordinateE0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignmentQrAA4AxisO3SetV_AA9AlignmentVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE28osliftContainerRelativeFrame_9alignmentQrAA4AxisO3SetV_AA9AlignmentVtFQOMQ _$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignmentQrAA4AxisO3SetV_AA9AlignmentVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE22containerRelativeFrame_5count4span7spacing9alignmentQrAA4AxisO3SetV_S2i12CoreGraphics7CGFloatVAA9AlignmentVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE33osliftContainerRelativeFrameCount_5count4span7spacing9alignmentQrAA4AxisO3SetV_S2i12CoreGraphics7CGFloatVAA9AlignmentVtFQOMQ _$s7SwiftUI4ViewPAAE22containerRelativeFrame_5count4span7spacing9alignmentQrAA4AxisO3SetV_S2i12CoreGraphics7CGFloatVAA9AlignmentVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignment_QrAA4AxisO3SetV_AA9AlignmentV12CoreGraphics7CGFloatVAN_AGtctF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE34osliftContainerRelativeFrameLength_9alignment_QrAA4AxisO3SetV_AA9AlignmentV12CoreGraphics7CGFloatVAO_AHtctFQOMQ _$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignment_QrAA4AxisO3SetV_AA9AlignmentV12CoreGraphics7CGFloatVAN_AGtctFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE17accessibilityHint_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18accessibilityLabel_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18accessibilityLabel_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGqd___SbtSyRd__lF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18accessibilityValue_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE19accessibilityHidden_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGSb_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE23accessibilityIdentifier_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGSS_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE25accessibilityScrollStatus_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE19defaultScrollAnchoryQrAA9UnitPointVSgF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftDefaultScrollAnchoryQrAA9UnitPointVSgFQOMQ _$s7SwiftUI4ViewPAAE19defaultScrollAnchoryQrAA9UnitPointVSgFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE19defaultScrollAnchor_3forQrAA9UnitPointVSg_AA0eF4RoleVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE29osliftDefaultScrollAnchorRole_3forQrAA9UnitPointVSg_AD06OsliftghI0VtFQOMQ _$s7SwiftUI4ViewPAAE19defaultScrollAnchor_3forQrAA9UnitPointVSg_AA0eF4RoleVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE14scrollPosition2id6anchorQrAA7BindingVyqd__SgG_AA9UnitPointVSgtSHRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE22osliftScrollPositionID2id6anchorQrAA7BindingVyqd__SgG_AA9UnitPointVSgtSHRd__lFQOMQ _$s7SwiftUI4ViewPAAE14scrollPosition2id6anchorQrAA7BindingVyqd__SgG_AA9UnitPointVSgtSHRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE14scrollPosition_6anchorQrAA7BindingVyAA06ScrollE0VG_AA9UnitPointVSgtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE20osliftScrollPosition_6anchorQrAA7BindingVyAD17OsliftUnreadValueVG_AA9UnitPointVSgtFQOMQ _$s7SwiftUI4ViewPAAE14scrollPosition_6anchorQrAA7BindingVyAA06ScrollE0VG_AA9UnitPointVSgtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18scrollClipDisabledyQrSbF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftScrollClipDisabledyQrSbFQOMQ _$s7SwiftUI4ViewPAAE18scrollClipDisabledyQrSbFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18scrollTargetLayout9isEnabledQrSb_tF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftScrollTargetLayout9isEnabledQrSb_tFQOMQ _$s7SwiftUI4ViewPAAE18scrollTargetLayout9isEnabledQrSb_tFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE20scrollTargetBehavioryQrqd__AA06ScrolleF0Rd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftScrollTargetBehavioryQrqd__lFQOMQ _$s7SwiftUI4ViewPAAE20scrollTargetBehavioryQrqd__AA06ScrolleF0Rd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE21scrollIndicatorsFlash8onAppearQrSb_tF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE27osliftScrollIndicatorsFlash8onAppearQrSb_tFQOMQ _$s7SwiftUI4ViewPAAE21scrollIndicatorsFlash8onAppearQrSb_tFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE20invalidatableContentyQrSbF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftInvalidatableContentyQrSbFQOMQ _$s7SwiftUI4ViewPAAE20invalidatableContentyQrSbFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftListSectionSpacingyQr12CoreGraphics7CGFloatVFQOMQ _$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18listSectionMarginsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftListSectionMarginsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtFQOMQ _$s7SwiftUI4ViewPAAE18listSectionMarginsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE13listRowInsetsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftListRowInsetsEdgesyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtFQOMQ _$s7SwiftUI4ViewPAAE13listRowInsetsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18presentationSizingyQrqd__AA012PresentationE0Rd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftPresentationSizingyQrqd__lFQOMQ _$s7SwiftUI4ViewPAAE18presentationSizingyQrqd__AA012PresentationE0Rd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE20navigationTransitionyQrqd__AA010NavigationE0Rd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftNavigationTransitionyQrqd__lFQOMQ _$s7SwiftUI4ViewPAAE20navigationTransitionyQrqd__AA010NavigationE0Rd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2inQrqd___AA9NamespaceV2IDVtSHRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE29osliftMatchedTransitionSource2id2inQrqd___AA9NamespaceV2IDVtSHRd__lFQOMQ _$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2inQrqd___AA9NamespaceV2IDVtSHRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2in13configurationQrqd___AA9NamespaceV2IDVqd_0_AA012EmptyMatchedeF13ConfigurationVXEtSHRd__AA0mefN0Rd_0_r0_lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE39osliftMatchedTransitionSourceConfigured2id2in13configurationQrqd___AA9NamespaceV2IDVqd_0_AD17OsliftUnreadValueVXEtSHRd__r0_lFQOMQ _$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2in13configurationQrqd___AA9NamespaceV2IDVqd_0_AA012EmptyMatchedeF13ConfigurationVXEtSHRd__AA0mefN0Rd_0_r0_lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE20buttonRepeatBehavioryQrAA06ButtoneF0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftButtonRepeatBehavioryQrAD17OsliftUnreadValueVFQOMQ _$s7SwiftUI4ViewPAAE20buttonRepeatBehavioryQrAA06ButtoneF0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE21searchToolbarBehavioryQrAA06SearcheF0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE27osliftSearchToolbarBehavioryQrAD17OsliftUnreadValueVFQOMQ _$s7SwiftUI4ViewPAAE21searchToolbarBehavioryQrAA06SearcheF0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE33searchPresentationToolbarBehavioryQrAA06SearchefG0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE39osliftSearchPresentationToolbarBehavioryQrAD17OsliftUnreadValueVFQOMQ _$s7SwiftUI4ViewPAAE33searchPresentationToolbarBehavioryQrAA06SearchefG0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE22tabBarMinimizeBehavioryQrAA03TabefG0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE28osliftTabBarMinimizeBehavioryQrAD17OsliftUnreadValueVFQOMQ _$s7SwiftUI4ViewPAAE22tabBarMinimizeBehavioryQrAA03TabefG0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE21scrollEdgeEffectStyle_3forQrAA06ScrollefG0VSg_AA0E0O3SetVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE27osliftScrollEdgeEffectStyle_3forQrAD17OsliftUnreadValueVSg_AA0G0O3SetVtFQOMQ _$s7SwiftUI4ViewPAAE21scrollEdgeEffectStyle_3forQrAA06ScrollefG0VSg_AA0E0O3SetVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE22scrollEdgeEffectHidden_3forQrSb_AA0E0O3SetVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE28osliftScrollEdgeEffectHidden_3forQrSb_AA0G0O3SetVtFQOMQ _$s7SwiftUI4ViewPAAE22scrollEdgeEffectHidden_3forQrSb_AA0E0O3SetVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE27toolbarMinimizationBehavior_3forQrAA07ToolbareF0V_AA0H9PlacementVdtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE33osliftToolbarMinimizationBehavior_3forQrAD17OsliftUnreadValueV_AA0F9PlacementVdtFQOMQ _$s7SwiftUI4ViewPAAE27toolbarMinimizationBehavior_3forQrAA07ToolbareF0V_AA0H9PlacementVdtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE23toolbarVerticalBehavioryQrAA07ToolbareF0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE29osliftToolbarVerticalBehavioryQrAD17OsliftUnreadValueVFQOMQ _$s7SwiftUI4ViewPAAE23toolbarVerticalBehavioryQrAA07ToolbareF0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE34attributedTextFormattingDefinitionyQrqd__AA010AttributedefG0Rd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE40osliftAttributedTextFormattingDefinitionyQrqd__lFQOMQ _$s7SwiftUI4ViewPAAE34attributedTextFormattingDefinitionyQrqd__AA010AttributedefG0Rd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE36textInputFormattingControlVisibility_3forQrAA0H0O_AA04TextefG9PlacementV3SetVtF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE42osliftTextInputFormattingControlVisibility_3forQrAA0J0O_AD17OsliftUnreadValueVtFQOMQ _$s7SwiftUI4ViewPAAE36textInputFormattingControlVisibility_3forQrAA0H0O_AA04TextefG9PlacementV3SetVtFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11glassEffect_2inQrAA5GlassV_qd__tAA5ShapeRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE17osliftGlassEffect_2inQrAD17OsliftUnreadValueV_qd__tAA5ShapeRd__lFQOMQ _$s7SwiftUI4ViewPAAE11glassEffect_2inQrAA5GlassV_qd__tAA5ShapeRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11hoverEffect_9isEnabledQrqd___SbtAA011CustomHoverE0Rd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE17osliftHoverEffect_9isEnabledQrqd___SbtlFQOMQ _$s7SwiftUI4ViewPAAE11hoverEffect_9isEnabledQrqd___SbtAA011CustomHoverE0Rd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE7gestureyQrqd__AA32UIGestureRecognizerRepresentableRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE26osliftRepresentableGestureyQrqd__lFQOMQ _$s7SwiftUI4ViewPAAE7gestureyQrqd__AA32UIGestureRecognizerRepresentableRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE13onHingeChange9isEnabled_QrSb_yAA06DeviceE7ContextV_AGtctF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE19osliftOnHingeChange9isEnabled_QrSb_yAD17OsliftUnreadValueV_AHtctFQOMQ _$s7SwiftUI4ViewPAAE13onHingeChange9isEnabled_QrSb_yAA06DeviceE7ContextV_AGtctFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE7toolbar8removingQrAA22ToolbarDefaultItemKindVSg_tF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE21osliftToolbarRemoving8removingQrAD17OsliftUnreadValueVSg_tFQOMQ _$s7SwiftUI4ViewPAAE7toolbar8removingQrAA22ToolbarDefaultItemKindVSg_tFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE19containerBackground_3forQrqd___AA09ContainerE9PlacementVtAA10ShapeStyleRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE30osliftContainerBackgroundStyle_3forQrqd___AD17OsliftUnreadValueVtAA05ShapeH0Rd__lFQOMQ _$s7SwiftUI4ViewPAAE19containerBackground_3forQrqd___AA09ContainerE9PlacementVtAA10ShapeStyleRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE19containerBackground3for9alignment7contentQrAA09ContainerE9PlacementV_AA9AlignmentVqd__yXEtAaBRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE32osliftContainerBackgroundContent3for9alignment7contentQrAD17OsliftUnreadValueV_AA9AlignmentVqd__yXEtAaBRd__lFQOMQ _$s7SwiftUI4ViewPAAE19containerBackground3for9alignment7contentQrAA09ContainerE9PlacementV_AA9AlignmentVqd__yXEtAaBRd__lFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE10onKeyPress_6phases6actionQrAA0E10EquivalentV_AA0eF0V6PhasesVAJ6ResultOAJctF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE16osliftOnKeyPress_6phases6actionQrAA0G10EquivalentV_AD17OsliftUnreadValueVA2KctFQOMQ _$s7SwiftUI4ViewPAAE10onKeyPress_6phases6actionQrAA0E10EquivalentV_AA0eF0V6PhasesVAJ6ResultOAJctFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI15ModifiedContentVA2A31AccessibilityAttachmentModifierVRs_rlE23accessibilityIdentifier_9isEnabledACyxAEGSS_SbtF
// OSLIFT_ALIASES_END
import SwiftUI
import UIKit

// A value of a type 16.5 does not have, passed by address and never read.
public struct OsliftUnreadValue {}

// ---- types ----

// SwiftUI's PlaceholderContentView<Value> has no constraint on Value, so its metadata accessor
// takes no witness table; it stands for the view a modifier was applied to, which it holds here.
public struct OsliftPlaceholderContentView<Value>: View {
	let content: AnyView
	public init<Content: View>(_ content: Content) { self.content = AnyView(content) }
	public var body: some View { content }
}

public struct OsliftContentMarginPlacement {
	let code: Int
	@_silgen_name("$s7SwiftUI22ContentMarginPlacementV9automaticACvgZ")
	public static func osliftAutomatic() -> OsliftContentMarginPlacement { .init(code: 0) }
	@_silgen_name("$s7SwiftUI22ContentMarginPlacementV06scrollC0ACvgZ")
	public static func osliftScrollContent() -> OsliftContentMarginPlacement { .init(code: 1) }
	@_silgen_name("$s7SwiftUI22ContentMarginPlacementV16scrollIndicatorsACvgZ")
	public static func osliftScrollIndicators() -> OsliftContentMarginPlacement { .init(code: 2) }
}

public struct OsliftScrollAnchorRole {
	let code: Int
	@_silgen_name("$s7SwiftUI16ScrollAnchorRoleV13initialOffsetACvgZ")
	public static func osliftInitialOffset() -> OsliftScrollAnchorRole { .init(code: 0) }
	@_silgen_name("$s7SwiftUI16ScrollAnchorRoleV11sizeChangesACvgZ")
	public static func osliftSizeChanges() -> OsliftScrollAnchorRole { .init(code: 1) }
	@_silgen_name("$s7SwiftUI16ScrollAnchorRoleV9alignmentACvgZ")
	public static func osliftAlignment() -> OsliftScrollAnchorRole { .init(code: 2) }
}

public struct OsliftToolbarTitleDisplayMode {
	let code: Int
	@_silgen_name("$s7SwiftUI23ToolbarTitleDisplayModeV9automaticACvgZ")
	public static func osliftAutomatic() -> OsliftToolbarTitleDisplayMode { .init(code: 0) }
	@_silgen_name("$s7SwiftUI23ToolbarTitleDisplayModeV6inlineACvgZ")
	public static func osliftInline() -> OsliftToolbarTitleDisplayMode { .init(code: 1) }
	@_silgen_name("$s7SwiftUI23ToolbarTitleDisplayModeV5largeACvgZ")
	public static func osliftLarge() -> OsliftToolbarTitleDisplayMode { .init(code: 2) }
	@_silgen_name("$s7SwiftUI23ToolbarTitleDisplayModeV11inlineLargeACvgZ")
	public static func osliftInlineLarge() -> OsliftToolbarTitleDisplayMode { .init(code: 3) }
}

public struct OsliftSensoryFeedback {
	// 0 selection, 1 success, 2 warning, 3 error, 4 impact (weight 0 light, 1 medium, 2 heavy;
	// flexibility 0 rigid, 1 soft, 2 solid).
	let kind: Int
	let style: Int
	let intensity: Double

	public struct Weight {
		let code: Int
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV6WeightV5lightAEvgZ")
		public static func osliftLight() -> Weight { .init(code: 0) }
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV6WeightV6mediumAEvgZ")
		public static func osliftMedium() -> Weight { .init(code: 1) }
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV6WeightV5heavyAEvgZ")
		public static func osliftHeavy() -> Weight { .init(code: 2) }
	}

	public struct Flexibility {
		let code: Int
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV11FlexibilityV5rigidAEvgZ")
		public static func osliftRigid() -> Flexibility { .init(code: 2) }
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV11FlexibilityV4softAEvgZ")
		public static func osliftSoft() -> Flexibility { .init(code: 0) }
		@_silgen_name("$s7SwiftUI15SensoryFeedbackV11FlexibilityV5solidAEvgZ")
		public static func osliftSolid() -> Flexibility { .init(code: 1) }
	}

	@_silgen_name("$s7SwiftUI15SensoryFeedbackV9selectionACvgZ")
	public static func osliftSelection() -> OsliftSensoryFeedback { .init(kind: 0, style: 0, intensity: 1) }
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV7successACvgZ")
	public static func osliftSuccess() -> OsliftSensoryFeedback { .init(kind: 1, style: 0, intensity: 1) }
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV7warningACvgZ")
	public static func osliftWarning() -> OsliftSensoryFeedback { .init(kind: 2, style: 0, intensity: 1) }
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV5errorACvgZ")
	public static func osliftError() -> OsliftSensoryFeedback { .init(kind: 3, style: 0, intensity: 1) }
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV6impactACvgZ")
	public static func osliftImpact() -> OsliftSensoryFeedback { .init(kind: 4, style: 1, intensity: 1) }
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV6impact6weight9intensityA2C6WeightV_SdtFZ")
	public static func osliftImpact(weight: Weight, intensity: Double) -> OsliftSensoryFeedback {
		.init(kind: 4, style: weight.code, intensity: intensity)
	}
	@_silgen_name("$s7SwiftUI15SensoryFeedbackV6impact11flexibility9intensityA2C11FlexibilityV_SdtFZ")
	public static func osliftImpact(flexibility: Flexibility, intensity: Double) -> OsliftSensoryFeedback {
		.init(kind: 4, style: flexibility.code, intensity: intensity)
	}

	func play() {
		switch kind {
		case 0:
			UISelectionFeedbackGenerator().selectionChanged()
		case 1, 2, 3:
			let type: UINotificationFeedbackGenerator.FeedbackType =
			    kind == 1 ? .success : kind == 2 ? .warning : .error
			UINotificationFeedbackGenerator().notificationOccurred(type)
		default:
			let style: UIImpactFeedbackGenerator.FeedbackStyle =
			    style == 0 ? .light : style == 2 ? .heavy : .medium
			UIImpactFeedbackGenerator(style: style).impactOccurred(intensity: CGFloat(intensity))
		}
	}
}

// What safeAreaPadding applies; 16.5 lays it out as clear insets on each edge asked for, 16 points
// where no length is given, as the system's default padding is.
public struct OsliftSafeAreaPaddingModifier: ViewModifier {
	let edges: Edge.Set
	let insets: EdgeInsets?

	@_silgen_name("$s7SwiftUI23SafeAreaPaddingModifierV5edges6insetsAcA4EdgeO3SetV_AA0I6InsetsVSgtcfC")
	public init(edges: Edge.Set, insets: EdgeInsets?) {
		self.edges = edges
		self.insets = insets
	}

	public func body(content: Content) -> some View {
		content.modifier(OsliftInsetSpacers(edges: edges, insets: insets ?? EdgeInsets(
		    top: 16, leading: 16, bottom: 16, trailing: 16)))
	}
}

struct OsliftInsetSpacers: ViewModifier {
	let edges: Edge.Set
	let insets: EdgeInsets

	func body(content: Content) -> some View {
		content
		    .safeAreaInset(edge: .top, spacing: 0) {
			    Color.clear.frame(height: edges.contains(.top) ? insets.top : 0)
		    }
		    .safeAreaInset(edge: .bottom, spacing: 0) {
			    Color.clear.frame(height: edges.contains(.bottom) ? insets.bottom : 0)
		    }
		    .safeAreaInset(edge: .leading, spacing: 0) {
			    Color.clear.frame(width: edges.contains(.leading) ? insets.leading : 0)
		    }
		    .safeAreaInset(edge: .trailing, spacing: 0) {
			    Color.clear.frame(width: edges.contains(.trailing) ? insets.trailing : 0)
		    }
	}
}

public struct OsliftNamedSpaceParameter {
	public var space: CoordinateSpace
}

// ---- modifiers with behaviour ----

struct OsliftOnChange<V: Equatable>: ViewModifier {
	let value: V
	let initial: Bool
	let action: (V, V) -> Void

	func body(content: Content) -> some View {
		content
		    .onAppear { if initial { action(value, value) } }
		    .onChange(of: value) { [value] newValue in action(value, newValue) }
	}
}

struct OsliftToolbarVisibility: ViewModifier {
	let visibility: Visibility
	let bars: [ToolbarPlacement]
	let background: Bool

	func bar(_ i: Int) -> ToolbarPlacement {
		bars.isEmpty ? .automatic : bars[min(i, bars.count - 1)]
	}

	func body(content: Content) -> some View {
		if background {
			content.toolbarBackground(visibility, for: bar(0))
			    .toolbarBackground(visibility, for: bar(1))
			    .toolbarBackground(visibility, for: bar(2))
		} else {
			content.toolbar(visibility, for: bar(0))
			    .toolbar(visibility, for: bar(1))
			    .toolbar(visibility, for: bar(2))
		}
	}
}

private func osliftFill(_ view: some View, _ axes: Axis.Set, _ alignment: Alignment) -> some View {
	view.frame(maxWidth: axes.contains(.horizontal) ? .infinity : nil,
	           maxHeight: axes.contains(.vertical) ? .infinity : nil, alignment: alignment)
}

extension View {
	@_silgen_name("$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___SbyyctSQRd__lF")
	public func osliftOnChange0<V: Equatable>(of value: V, initial: Bool,
	                                          _ action: @escaping () -> Void) -> some View {
		modifier(OsliftOnChange(value: value, initial: initial, action: { _, _ in action() }))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___Sbyqd___qd__tctSQRd__lF")
	public func osliftOnChange2<V: Equatable>(of value: V, initial: Bool,
	                                          _ action: @escaping (V, V) -> Void) -> some View {
		modifier(OsliftOnChange(value: value, initial: initial, action: action))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE9animation_4bodyQrAA9AnimationVSg_qd__AA018PlaceholderContentC0VyxGXEtAaBRd__lF")
	public func osliftAnimationBody<V: View>(
		_ animation: Animation?, body: (OsliftPlaceholderContentView<Self>) -> V) -> some View {
		body(OsliftPlaceholderContentView(self)).animation(animation)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE18accessibilityLabel7contentQrqd__AA018PlaceholderContentC0VyxGXE_tAaBRd__lF")
	public func osliftAccessibilityLabelContent<V: View>(
		content: (OsliftPlaceholderContentView<Self>) -> V) -> some View {
		self
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue9repeating7content9keyframesQrqd___Sbqd_0_AA018PlaceholderContentC0VyxG_qd__tYbcqd_1_qd__ct0G0Qyd_1_Rsd__AaBRd_0_AA9KeyframesRd_1_r1_lF")
	public func osliftKeyframeAnimatorRepeating<Value, Content: View, K>(
		initialValue: Value, repeating: Bool,
		content: @escaping (OsliftPlaceholderContentView<Self>, Value) -> Content,
		keyframes: @escaping (Value) -> K) -> some View {
		content(OsliftPlaceholderContentView(self), initialValue)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE16keyframeAnimator12initialValue7trigger7content9keyframesQrqd___qd_0_qd_1_AA018PlaceholderContentC0VyxG_qd__tYbcqd_2_qd__ct0G0Qyd_2_Rsd__SQRd_0_AaBRd_1_AA9KeyframesRd_2_r2_lF")
	public func osliftKeyframeAnimatorTrigger<Value, T: Equatable, Content: View, K>(
		initialValue: Value, trigger: T,
		content: @escaping (OsliftPlaceholderContentView<Self>, Value) -> Content,
		keyframes: @escaping (Value) -> K) -> some View {
		content(OsliftPlaceholderContentView(self), initialValue)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE15sensoryFeedback7trigger_Qrqd___AA07SensoryE0VSgqd___qd__tctSQRd__lF")
	public func osliftSensoryFeedback<T: Equatable>(
		trigger: T, _ feedback: @escaping (T, T) -> OsliftSensoryFeedback?) -> some View {
		onChange(of: trigger) { [trigger] newValue in feedback(trigger, newValue)?.play() }
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgAA22ContentMarginPlacementVtF")
	public func osliftContentMarginsLength(_ edges: Edge.Set, _ length: CGFloat?,
	                                       for placement: OsliftContentMarginPlacement) -> some View {
		let l = placement.code == 2 ? 0 : (length ?? 16)
		return modifier(OsliftInsetSpacers(edges: edges, insets: EdgeInsets(
		    top: l, leading: l, bottom: l, trailing: l)))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE14contentMargins__3forQrAA4EdgeO3SetV_AA0G6InsetsVAA22ContentMarginPlacementVtF")
	public func osliftContentMarginsInsets(_ edges: Edge.Set, _ insets: EdgeInsets,
	                                       for placement: OsliftContentMarginPlacement) -> some View {
		modifier(OsliftInsetSpacers(edges: placement.code == 2 ? [] : edges, insets: insets))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE21navigationDestination4item11destinationQrAA7BindingVyqd__SgG_qd_0_qd__ctSHRd__AaBRd_0_r0_lF")
	public func osliftNavigationDestinationItem<D: Hashable, C: View>(
		item: Binding<D?>, destination: @escaping (D) -> C) -> some View {
		navigationDestination(isPresented: Binding(
		    get: { item.wrappedValue != nil },
		    set: { if !$0 { item.wrappedValue = nil } })) {
			if let value = item.wrappedValue {
				destination(value)
			}
		}
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE7popover11isPresented16attachmentAnchor7contentQrAA7BindingVySbG_AA017PopoverAttachmentH0Oqd__yctAaBRd__lF")
	public func osliftPopover<V: View>(isPresented: Binding<Bool>,
	                                   attachmentAnchor: PopoverAttachmentAnchor,
	                                   content: @escaping () -> V) -> some View {
		sheet(isPresented: isPresented, onDismiss: nil, content: content)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE7popover4item16attachmentAnchor7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentG0Oqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lF")
	public func osliftPopoverItem<I: Identifiable, V: View>(
		item: Binding<I?>, attachmentAnchor: PopoverAttachmentAnchor,
		content: @escaping (I) -> V) -> some View {
		sheet(item: item, onDismiss: nil, content: content)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE11popoverCore11isPresented16attachmentAnchor10arrowEdges0F10Detachable7contentQrAA7BindingVySbG_AA017PopoverAttachmentI0OAA4EdgeO3SetVSgSbqd__yctAaBRd__lF")
	public func osliftPopoverCore<V: View>(isPresented: Binding<Bool>,
	                                       attachmentAnchor: PopoverAttachmentAnchor,
	                                       arrowEdges: Edge.Set?, isDetachable: Bool,
	                                       content: @escaping () -> V) -> some View {
		sheet(isPresented: isPresented, onDismiss: nil, content: content)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE11popoverCore4item16attachmentAnchor10arrowEdges7contentQrAA7BindingVyqd__SgG_AA017PopoverAttachmentH0OAA4EdgeO3SetVSgqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lF")
	public func osliftPopoverCoreItem<I: Identifiable, V: View>(
		item: Binding<I?>, attachmentAnchor: PopoverAttachmentAnchor, arrowEdges: Edge.Set?,
		content: @escaping (I) -> V) -> some View {
		sheet(item: item, onDismiss: nil, content: content)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE10searchable4text11isPresented9placement6promptQrAA7BindingVySSG_AJySbGAA20SearchFieldPlacementVAA4TextVSgtF")
	public func osliftSearchablePresented(text: Binding<String>, isPresented: Binding<Bool>,
	                                      placement: SearchFieldPlacement,
	                                      prompt: Text?) -> some View {
		searchable(text: text, placement: placement, prompt: prompt)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE11safeAreaBar4edge9alignment7spacing7contentQrAA12VerticalEdgeO_AA19HorizontalAlignmentV12CoreGraphics7CGFloatVSgqd__yXEtAaBRd__lF")
	public func osliftSafeAreaBar<V: View>(edge: VerticalEdge, alignment: HorizontalAlignment,
	                                       spacing: CGFloat?, content: () -> V) -> some View {
		safeAreaInset(edge: edge, alignment: alignment, spacing: spacing, content: content)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE23toolbarTitleDisplayModeyQrAA07ToolbarefG0VF")
	public func osliftToolbarTitleDisplayMode(_ mode: OsliftToolbarTitleDisplayMode) -> some View {
		navigationBarTitleDisplayMode(mode.code == 2 ? .large : mode.code == 0 ? .automatic : .inline)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE17toolbarVisibility_3forQrAA0E0O_AA16ToolbarPlacementVdtF")
	public func osliftToolbarVisibility(_ visibility: Visibility,
	                                    for bars: ToolbarPlacement...) -> some View {
		modifier(OsliftToolbarVisibility(visibility: visibility, bars: bars, background: false))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE27toolbarBackgroundVisibility_3forQrAA0F0O_AA16ToolbarPlacementVdtF")
	public func osliftToolbarBackgroundVisibility(_ visibility: Visibility,
	                                              for bars: ToolbarPlacement...) -> some View {
		modifier(OsliftToolbarVisibility(visibility: visibility, bars: bars, background: true))
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE12onTapGesture5count15coordinateSpace7performQrSi_qd__ySo7CGPointVctAA010CoordinateI8ProtocolRd__lF")
	public func osliftOnTapGestureSpace<C>(count: Int, coordinateSpace: C,
	                                       perform action: @escaping (CGPoint) -> Void) -> some View {
		onTapGesture(count: count, coordinateSpace: CoordinateSpace.local, perform: action)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE15coordinateSpaceyQrAA015NamedCoordinateE0VF")
	public func osliftCoordinateSpaceNamed(_ name: OsliftNamedSpaceParameter) -> some View {
		var label = AnyHashable("_oslift.unnamed")
		if case .named(let n) = name.space {
			label = n
		}
		return coordinateSpace(name: label)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignmentQrAA4AxisO3SetV_AA9AlignmentVtF")
	public func osliftContainerRelativeFrame(_ axes: Axis.Set, alignment: Alignment) -> some View {
		osliftFill(self, axes, alignment)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE22containerRelativeFrame_5count4span7spacing9alignmentQrAA4AxisO3SetV_S2i12CoreGraphics7CGFloatVAA9AlignmentVtF")
	public func osliftContainerRelativeFrameCount(_ axes: Axis.Set, count: Int, span: Int,
	                                              spacing: CGFloat,
	                                              alignment: Alignment) -> some View {
		osliftFill(self, axes, alignment)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE22containerRelativeFrame_9alignment_QrAA4AxisO3SetV_AA9AlignmentV12CoreGraphics7CGFloatVAN_AGtctF")
	public func osliftContainerRelativeFrameLength(
		_ axes: Axis.Set, alignment: Alignment,
		_ length: @escaping (CGFloat, Axis) -> CGFloat) -> some View {
		osliftFill(self, axes, alignment)
	}

	// ---- accessibility, with isEnabled ----

	@_silgen_name("$s7SwiftUI4ViewPAAE17accessibilityHint_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF")
	public func osliftAccessibilityHint(_ hint: Text, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		isEnabled ? accessibilityHint(hint) : accessibilityHidden(false)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE18accessibilityLabel_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF")
	public func osliftAccessibilityLabelText(_ label: Text, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		isEnabled ? accessibilityLabel(label) : accessibilityHidden(false)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE18accessibilityLabel_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGqd___SbtSyRd__lF")
	public func osliftAccessibilityLabelString<S: StringProtocol>(_ label: S, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		isEnabled ? accessibilityLabel(label) : accessibilityHidden(false)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE18accessibilityValue_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF")
	public func osliftAccessibilityValue(_ value: Text, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		isEnabled ? accessibilityValue(value) : accessibilityHidden(false)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE19accessibilityHidden_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGSb_SbtF")
	public func osliftAccessibilityHidden(_ hidden: Bool, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		accessibilityHidden(isEnabled && hidden)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE23accessibilityIdentifier_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGSS_SbtF")
	public func osliftAccessibilityIdentifier(_ identifier: String, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		isEnabled ? accessibilityIdentifier(identifier) : accessibilityHidden(false)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE25accessibilityScrollStatus_9isEnabledAA15ModifiedContentVyxAA31AccessibilityAttachmentModifierVGAA4TextV_SbtF")
	public func osliftAccessibilityScrollStatus(_ status: Text, isEnabled: Bool)
		-> ModifiedContent<Self, AccessibilityAttachmentModifier> {
		accessibilityHidden(false)
	}

	// ---- the view unchanged ----

	@_silgen_name("$s7SwiftUI4ViewPAAE19defaultScrollAnchoryQrAA9UnitPointVSgF")
	public func osliftDefaultScrollAnchor(_ anchor: UnitPoint?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE19defaultScrollAnchor_3forQrAA9UnitPointVSg_AA0eF4RoleVtF")
	public func osliftDefaultScrollAnchorRole(_ anchor: UnitPoint?,
	                                          for role: OsliftScrollAnchorRole) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE14scrollPosition2id6anchorQrAA7BindingVyqd__SgG_AA9UnitPointVSgtSHRd__lF")
	public func osliftScrollPositionID<ID: Hashable>(id: Binding<ID?>,
	                                                 anchor: UnitPoint?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE14scrollPosition_6anchorQrAA7BindingVyAA06ScrollE0VG_AA9UnitPointVSgtF")
	public func osliftScrollPosition(_ position: Binding<OsliftUnreadValue>,
	                                 anchor: UnitPoint?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE18scrollClipDisabledyQrSbF")
	public func osliftScrollClipDisabled(_ disabled: Bool) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE18scrollTargetLayout9isEnabledQrSb_tF")
	public func osliftScrollTargetLayout(isEnabled: Bool) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE20scrollTargetBehavioryQrqd__AA06ScrolleF0Rd__lF")
	public func osliftScrollTargetBehavior<B>(_ behavior: B) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE21scrollIndicatorsFlash8onAppearQrSb_tF")
	public func osliftScrollIndicatorsFlash(onAppear: Bool) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE20invalidatableContentyQrSbF")
	public func osliftInvalidatableContent(_ invalidatable: Bool) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVF")
	public func osliftListSectionSpacing(_ spacing: CGFloat) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE18listSectionMarginsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtF")
	public func osliftListSectionMargins(_ edges: Edge.Set, _ length: CGFloat?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE13listRowInsetsyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtF")
	public func osliftListRowInsetsEdges(_ edges: Edge.Set, _ length: CGFloat?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE18presentationSizingyQrqd__AA012PresentationE0Rd__lF")
	public func osliftPresentationSizing<S>(_ sizing: S) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE20navigationTransitionyQrqd__AA010NavigationE0Rd__lF")
	public func osliftNavigationTransition<T>(_ transition: T) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2inQrqd___AA9NamespaceV2IDVtSHRd__lF")
	public func osliftMatchedTransitionSource<ID: Hashable>(id: ID,
	                                                        in namespace: Namespace.ID) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE23matchedTransitionSource2id2in13configurationQrqd___AA9NamespaceV2IDVqd_0_AA012EmptyMatchedeF13ConfigurationVXEtSHRd__AA0mefN0Rd_0_r0_lF")
	public func osliftMatchedTransitionSourceConfigured<ID: Hashable, S>(
		id: ID, in namespace: Namespace.ID,
		configuration: (OsliftUnreadValue) -> S) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE20buttonRepeatBehavioryQrAA06ButtoneF0VF")
	public func osliftButtonRepeatBehavior(_ behavior: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE21searchToolbarBehavioryQrAA06SearcheF0VF")
	public func osliftSearchToolbarBehavior(_ behavior: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE33searchPresentationToolbarBehavioryQrAA06SearchefG0VF")
	public func osliftSearchPresentationToolbarBehavior(_ behavior: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE22tabBarMinimizeBehavioryQrAA03TabefG0VF")
	public func osliftTabBarMinimizeBehavior(_ behavior: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE21scrollEdgeEffectStyle_3forQrAA06ScrollefG0VSg_AA0E0O3SetVtF")
	public func osliftScrollEdgeEffectStyle(_ style: OsliftUnreadValue?,
	                                        for edges: Edge.Set) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE22scrollEdgeEffectHidden_3forQrSb_AA0E0O3SetVtF")
	public func osliftScrollEdgeEffectHidden(_ hidden: Bool, for edges: Edge.Set) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE27toolbarMinimizationBehavior_3forQrAA07ToolbareF0V_AA0H9PlacementVdtF")
	public func osliftToolbarMinimizationBehavior(_ behavior: OsliftUnreadValue,
	                                              for bars: ToolbarPlacement...) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE23toolbarVerticalBehavioryQrAA07ToolbareF0VF")
	public func osliftToolbarVerticalBehavior(_ behavior: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE34attributedTextFormattingDefinitionyQrqd__AA010AttributedefG0Rd__lF")
	public func osliftAttributedTextFormattingDefinition<D>(_ definition: D) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE36textInputFormattingControlVisibility_3forQrAA0H0O_AA04TextefG9PlacementV3SetVtF")
	public func osliftTextInputFormattingControlVisibility(
		_ visibility: Visibility, for placement: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE11glassEffect_2inQrAA5GlassV_qd__tAA5ShapeRd__lF")
	public func osliftGlassEffect<S: Shape>(_ glass: OsliftUnreadValue, in shape: S) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE11hoverEffect_9isEnabledQrqd___SbtAA011CustomHoverE0Rd__lF")
	public func osliftHoverEffect<E>(_ effect: E, isEnabled: Bool) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE7gestureyQrqd__AA32UIGestureRecognizerRepresentableRd__lF")
	public func osliftRepresentableGesture<G>(_ gesture: G) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE13onHingeChange9isEnabled_QrSb_yAA06DeviceE7ContextV_AGtctF")
	public func osliftOnHingeChange(isEnabled: Bool,
	                                _ action: @escaping (OsliftUnreadValue, OsliftUnreadValue) -> Void)
		-> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE7toolbar8removingQrAA22ToolbarDefaultItemKindVSg_tF")
	public func osliftToolbarRemoving(removing kind: OsliftUnreadValue?) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE19containerBackground_3forQrqd___AA09ContainerE9PlacementVtAA10ShapeStyleRd__lF")
	public func osliftContainerBackgroundStyle<S: ShapeStyle>(
		_ style: S, for placement: OsliftUnreadValue) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE19containerBackground3for9alignment7contentQrAA09ContainerE9PlacementV_AA9AlignmentVqd__yXEtAaBRd__lF")
	public func osliftContainerBackgroundContent<V: View>(
		for placement: OsliftUnreadValue, alignment: Alignment, content: () -> V) -> some View { self }

	@_silgen_name("$s7SwiftUI4ViewPAAE10onKeyPress_6phases6actionQrAA0E10EquivalentV_AA0eF0V6PhasesVAJ6ResultOAJctF")
	public func osliftOnKeyPress(_ key: KeyEquivalent, phases: OsliftUnreadValue,
	                             action: @escaping (OsliftUnreadValue) -> OsliftUnreadValue)
		-> some View { self }
}

extension ModifiedContent where Modifier == AccessibilityAttachmentModifier {
	@_silgen_name("$s7SwiftUI15ModifiedContentVA2A31AccessibilityAttachmentModifierVRs_rlE23accessibilityIdentifier_9isEnabledACyxAEGSS_SbtF")
	public func osliftAccessibilityIdentifierEnabled(_ identifier: String, isEnabled: Bool)
		-> ModifiedContent<Content, Modifier> {
		isEnabled ? accessibilityIdentifier(identifier) : accessibilityHidden(false)
	}
}
