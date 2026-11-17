// Room for the class metadata record static_array_storage.c builds at load time, with the exported
// symbol on its address point.
//
// Reserved space and not a variable: the app's fixups write the address *of this symbol* into the
// isa field of every statically laid out array, so the symbol has to be the record rather than
// refer to it. A class record also extends backwards from the pointer everyone holds, by a prefix
// whose size is read out of the record copied in, so the space before the symbol is generous.
	.section __DATA,__data
	.p2align 3

	.private_extern _oslift_metadata_region
	.globl _oslift_metadata_region
_oslift_metadata_region:
	.space 128

	.globl "_$ss20__StaticArrayStorageCN"
"_$ss20__StaticArrayStorageCN":
	.space 4096

	.private_extern _oslift_metadata_region_end
	.globl _oslift_metadata_region_end
_oslift_metadata_region_end:
	.space 8
