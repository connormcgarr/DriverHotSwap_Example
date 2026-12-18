/*++
* Copyright (c) Connor McGarr. All rights reserved.
*
* @file:      DriverHotSwap_SectionParser/Main.cpp
*
* @summary:   DriverHotSwap_SectionParser entry point.
*
* @author:    Connor McGarr (@33y0re)
*
* @copyright  Use of this source code is governed by a MIT-style license that
*             can be found in the LICENSE file.
*
--*/
#include <Windows.h>
#include <stdio.h>

EXTERN_C_START
PVOID
RtlImageDirectoryEntryToData (
    _In_ PVOID BaseOfImage,
    _In_ BOOLEAN MappedAsImage,
    _In_ USHORT DirectoryEntry,
    _Out_ PULONG Size
    );
EXTERN_C_END

//
// Driver Hot-Swap section name
//
#define SHSEPT_SECTION_NAME ".shsept"

/**
*
* @brief Prints the return register information.
* @param[in] ReturnType - The Driver Hot-Swap return type.
* @return The return type/info as a string.
*
*/
static
FORCEINLINE
const
char*
DisplayDriverHotSwapReturnType (
    _In_ IMAGE_HOTSWAP_ARM64_ENDPOINT_INFO_CC_RETURN ReturnType
    )
{
    switch (ReturnType)
    {
        case EndpointReturnTypeNone: return "Return register: void";
        case EndpointReturnTypeX0: return "Return register: X0";
        case EndpointReturnTypeX0_X1: return "Return registers: X0 + X1";
        case EndpointReturnTypeX0_X2: return "Return registers: X0 + X2";
        case EndpointReturnTypeX0_X3: return "Return registers: X0 + X3";
        case EndpointReturnTypeQ0: return "Return register: Q0";
        case EndpointReturnTypeQ0_Q1: return "Return register: Q0 + Q1";
        case EndpointReturnTypeQ0_Q2: return "Return register: Q0 + Q2";
        case EndpointReturnTypeQ0_Q3: return "Return register: Q0 + Q3";
        case EndpointReturnTypeX8: return "Return register: X8";
        default: return "Unknown return register";
    }
}

/**
*
* @brief Loads the target driver to parse.
* @param[in] DriverPath - The path to the target driver.
* @param[out] ShsEptSectionAddress - The base address of the driver.
* @return ERROR_SUCCESS on success, otherwise appropriate Win32 error.
*
*/
static
uint32_t
LoadDriverAsData (
    _In_ const wchar_t* DriverPath,
    _Out_ void** DriverBaseAddress
    )
{
    HMODULE targetDriver;
    uint32_t error;

    *DriverBaseAddress = nullptr;

    targetDriver = LoadLibraryExW(DriverPath,
                                  NULL,
                                  DONT_RESOLVE_DLL_REFERENCES);
    if (targetDriver == NULL)
    {
        error = GetLastError();
        wprintf(L"[-] Error! Could not load %s! GLE: %d\n", DriverPath, error);
        goto Exit;
    }

    *DriverBaseAddress = (void*)(targetDriver);
    error = ERROR_SUCCESS;

Exit:
    return error;
}

/**
*
* @brief Retrieves the address of the .shsept section.
* @param[in] DriverBaseAddress - The base address of the target driver.
* @param[out] ShsEptSectionAddress - Base address of the .shsept section.
* @return ERROR_SUCCESS on success, otherwise appropriate Win32 error.
*
*/
static
uint32_t
GetDriverShsEptSection (
    _In_ void* DriverBaseAddress,
    _Out_ void** ShsEptSectionAddress
    )
{
    uint32_t error;
    PIMAGE_DOS_HEADER dosHeader;
    PIMAGE_NT_HEADERS ntHeaders;
    uint32_t numberOfSections;
    PIMAGE_SECTION_HEADER sectionHeader;

    error = ERROR_INVALID_PARAMETER;
    ntHeaders = nullptr;
    numberOfSections = 0;
    sectionHeader = nullptr;

    *ShsEptSectionAddress = nullptr;

    //
    // DOS header validation.
    //
    dosHeader = (PIMAGE_DOS_HEADER)(DriverBaseAddress);
    if (dosHeader == nullptr)
    {
        wprintf(L"[-] Error! Invalid driver format (DOS header).\n");
        goto Exit;
    }

    if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE)
    {
        wprintf(L"[-] Error! Invalid driver format (DOS header).\n");
        goto Exit;
    }

    //
    // NT headers validation.
    //
    ntHeaders = (PIMAGE_NT_HEADERS)((const uint8_t*)(DriverBaseAddress) + dosHeader->e_lfanew);
    if (ntHeaders == nullptr)
    {
        wprintf(L"[-] Error! Invalid driver format (NT headers).\n");
        goto Exit;
    }

    if (ntHeaders->Signature != IMAGE_NT_SIGNATURE)
    {
        wprintf(L"[-] Error! Invalid driver format (NT headers).\n");
        goto Exit;
    }

    //
    // Iterate over our sections and find .shsept
    //
    numberOfSections = ntHeaders->FileHeader.NumberOfSections;
    if (numberOfSections == 0)
    {
        wprintf(L"[-] Error! Invalid driver format (NT headers).\n");
        goto Exit;
    }

    //
    // Get the first section.
    //
    sectionHeader = IMAGE_FIRST_SECTION(ntHeaders);

    //
    // N.B. Our first loop iteration will check if we are nullptr or not.
    //
    for (uint32_t i = 0; i < numberOfSections; i++)
    {
        PIMAGE_SECTION_HEADER currentHeader;

        currentHeader = &sectionHeader[i];
        if (currentHeader == nullptr)
        {
            //
            // We are done here.
            //
            break;
        }

        if (strcmp((const char*)(currentHeader->Name), SHSEPT_SECTION_NAME) == 0)
        {
            *ShsEptSectionAddress = (void*)((const uint8_t*)(DriverBaseAddress) + currentHeader->VirtualAddress);
            error = ERROR_SUCCESS;
            goto Exit;
        }

    }

    //
    // If execution made it here, we did not exit early after finding out section.
    //
    error = ERROR_NOT_FOUND;

Exit:
    return error;
}

/**
*
* @brief Parses the .shsept section.
* @param[in] ShsEptSectionAddress - Base address of the .shsept section.
* @return ERROR_SUCCESS on success, otherwise appropriate Win32 error.
*
*/
static
uint32_t
ParseShsEptSection (
    _In_ void* ShsEptSectionAddress
    )
{
    uint32_t error;
    PIMAGE_HOTSWAP_ENDPOINT_INFO_HEADER_V2 header;
    PIMAGE_HOTSWAP_ARM64_ENDPOINT_INFO_ENTRY_V2 entry;
    bool anyHotSwapInfoPresent;
    uint32_t numOfEntries;

    error = ERROR_INVALID_PARAMETER;
    header = nullptr;
    entry = nullptr;
    anyHotSwapInfoPresent = false;
    numOfEntries = 0;

    header = (PIMAGE_HOTSWAP_ENDPOINT_INFO_HEADER_V2)(ShsEptSectionAddress);
    if (header == nullptr)
    {
        wprintf(L"[-] Error! Empty PIMAGE_HOTSWAP_ENDPOINT_INFO_HEADER_V2.\n");
        goto Exit;
    }

    numOfEntries = header->Count;
    if (numOfEntries == 0)
    {
        wprintf(L"[-] Error! No Driver Hot-Swap info present!\n");
        goto Exit;
    }

    wprintf(L"\n----------------Driver Hot-Swap Info (%d functions present)----------------\n", numOfEntries);

    //
    // Data begins right after the header.
    //
    entry = (PIMAGE_HOTSWAP_ARM64_ENDPOINT_INFO_ENTRY_V2)((const uint8_t*)(header) + sizeof(IMAGE_HOTSWAP_ENDPOINT_INFO_HEADER_V2));

    //
    // Iterate over our endpoint info!
    //
    for (uint32_t i = 0; i < numOfEntries; i++)
    {
        if (entry == nullptr)
        {
            break;
        }

        if (!anyHotSwapInfoPresent)
        {
            anyHotSwapInfoPresent = true;
        }

        wprintf(L"  [>] Function name: %S\n", (const char*)(&entry->Name));
        wprintf(L"      [>] Offset to function: %lx\n", entry->Common.Rva);

        //
        // N.B., DisplayDriverHotSwapReturnType is a simply wrapper that stringifies each supported type.
        //
        wprintf(L"  [>] %S\n", DisplayDriverHotSwapReturnType(entry->ReturnType));
        wprintf(L"  [>] Number of integer args: %d\n", entry->IntArgs);
        wprintf(L"  [>] Number of float args: %d\n", entry->FloatArgs);
        wprintf(L"  [>] Stack size needed for function args: %d\n", entry->ArgStackSize);
        wprintf(L"\n");

        //
        // Advance to the next variable-length entry using Common.Size.
        //
        entry = (PIMAGE_HOTSWAP_ARM64_ENDPOINT_INFO_ENTRY_V2)((const uint8_t*)(&entry->Common) + entry->Common.Size);
    }

    if (!anyHotSwapInfoPresent)
    {
        wprintf(L"[-] No Driver Hot-Swap info present!\n");
        goto Exit;
    }

    error = ERROR_SUCCESS;

Exit:
    return error;
}

static
void
GetHotPatchFlags (
    _In_ void* DriverBaseAddress
    )
{
    ULONG size;
    PIMAGE_LOAD_CONFIG_DIRECTORY64 loadConfig;
    

    size = 0;
    loadConfig = nullptr;

    loadConfig = (PIMAGE_LOAD_CONFIG_DIRECTORY64)RtlImageDirectoryEntryToData(DriverBaseAddress,
                                                                              TRUE,
                                                                              IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG,
                                                                              &size);
    if (loadConfig == nullptr)
    {
        wprintf(L"[-] Could not fetch load config for driver!\n");
        goto Exit;
    }

Exit:
    return;
}


/**
*
* @brief DriverHotSwap_SectionParser entry point.
* @param[in] argc - The number of items in argv.
* @param[in] argv - The array of arguments passed to the program.
* @return ERROR_SUCCESS on success, otherwise appropriate Win32 error.
*
*/
int
wmain (
    _In_ int argc,
    _In_ wchar_t** argv
    )
{
    uint32_t error;
    const wchar_t* driverPath;
    void* driverBaseAddress;
    void* shsEptSectionAddress;

    error = ERROR_INVALID_PARAMETER;
    driverPath = nullptr;
    driverBaseAddress = nullptr;
    shsEptSectionAddress = nullptr;

    if (argc != 2)
    {
        wprintf(L"[+] Usage: .\\DriverHotSwap_SectionParser.exe <path_to_driver>\n");
        goto Exit;
    }

    driverPath = argv[1];
    if (driverPath == nullptr)
    {
        wprintf(L"[-] Error! Please specify a driver to parse.\n");
        goto Exit;
    }

    //
    // Load the driver as data.
    //
    error = LoadDriverAsData(driverPath,
                             &driverBaseAddress);
    if (error != ERROR_SUCCESS)
    {
        //
        // Already traced
        //
        goto Exit;
    }

    //
    // Get the base address of our.shsept section.
    //
    error = GetDriverShsEptSection(driverBaseAddress,
                                   &shsEptSectionAddress);
    if (error != ERROR_SUCCESS)
    {
        //
        // Already traced
        //
        goto Exit;
    }

    //
    // Parse the section
    //
    error = ParseShsEptSection(shsEptSectionAddress);
    if (error != ERROR_SUCCESS)
    {
        //
        // Already traced
        //
        goto Exit;
    }

    GetHotPatchFlags(driverBaseAddress);

    error = ERROR_SUCCESS;

Exit:
    return error;
}