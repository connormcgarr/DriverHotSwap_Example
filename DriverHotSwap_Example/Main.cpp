#include <ntddk.h>

typedef struct _DRIVER_HOTSWAP_EXAMPLE_STRUCT
{
	WCHAR* EmptyString;
	ULONG EmptyUint32;
	UINT16 EmptyUint16Array[2];
} DRIVER_HOTSWAP_EXAMPLE_STRUCT, *PDRIVER_HOTSWAP_EXAMPLE_STRUCT;

//
// Exported example global data that may be used elsewhere.
//
__declspec(dllexport)
DRIVER_HOTSWAP_EXAMPLE_STRUCT g_GlobalDataForHotSwap = {0};

//
// Example of a name with C-linkage (no name-mangling).
//
EXTERN_C_START
__declspec(dllexport)
int
Add (
	_In_ int Value1,
	_In_ int Value2
	)
{
	return (Value1 + Value2);
}
EXTERN_C_END

//
// Name should contain C++ name-mangling
//
__declspec(dllexport)
void*
ExampleCppFunc (
	_In_ DRIVER_HOTSWAP_EXAMPLE_STRUCT* ExampleStruct
	)
{
	WCHAR* emptyString = ExampleStruct->EmptyString;
	ULONG emptyUint32t = ExampleStruct->EmptyUint32;
	UINT16* emptyUint16Array = (UINT16*)(&ExampleStruct->EmptyUint16Array);

	emptyString;
	emptyUint32t;
	emptyUint16Array;

	g_GlobalDataForHotSwap.EmptyUint32 = 0;

	return nullptr;
}

EXTERN_C_START
_Function_class_(DRIVER_UNLOAD )
void
DriverUnload (
	_In_ PDRIVER_OBJECT DriverObject
	)
{
	UNREFERENCED_PARAMETER(DriverObject);

	return;
}
EXTERN_C_END

EXTERN_C_START
_Function_class_(DRIVER_ENTRY)
NTSTATUS
DriverEntry (
	_In_ PDRIVER_OBJECT DriverObject,
	_In_ PCUNICODE_STRING RegistryPath
	)
{
	NTSTATUS status;
	DRIVER_PROXY_EXTENSION_CREATION_FLAGS creationFlags;
	PDRIVER_PROXY_EXTENSION driverProxyExt;
	PDRIVER_PROXY_ENDPOINT_FUNCTION endpointFunction;

	UNREFERENCED_PARAMETER(RegistryPath);

	driverProxyExt = nullptr;
	endpointFunction = nullptr;

	RtlZeroMemory(&creationFlags, sizeof(creationFlags));

	creationFlags.AsUlong = 0;

	status = IoCreateDriverProxyExtension(DriverObject,
										  creationFlags,
									      &driverProxyExt);

	//
	// IoCreateDriverProxyExtension is unsupported currently
	//
	if (!NT_SUCCESS(status))
	{
		goto Exit;
	}

	//
	// SHSEndpointWrapperDetect compiler flag forces us to always go through the Driver Hot-Swap
	// function getter.
	//
	IoGetDriverProxyWrapperFromEndpoint(driverProxyExt,
										DriverUnload,
										endpointFunction);

	DriverObject->DriverUnload = (PDRIVER_UNLOAD)(endpointFunction);

	//
	// Because Driver Hot-Swap is not fully enabled the Io*DriverProxy* functions will fail.
	// Make sure our driver is always loaded unconditionally.
	//
Exit:
	return STATUS_SUCCESS;
}
EXTERN_C_END