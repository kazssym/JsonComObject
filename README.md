# JsonComObject

[![MSBuild](https://github.com/kazssym/JsonComObject/actions/workflows/msbuild.yml/badge.svg)](https://github.com/kazssym/JsonComObject/actions/workflows/msbuild.yml)

A small Windows COM/ATL in-process server that parses JSON and exposes the result as automation-friendly COM values. It targets legacy Windows applications and automation hosts that do not provide native JSON support.

**Status:** Early development. The parser supports all standard JSON value types, including objects and arrays; the COM API is still evolving and is not yet a stable public contract.

## Current progress

`JsonParser.ParseJson` currently converts:

| JSON value | COM `VARIANT` value |
| --- | --- |
| `null` | `VT_NULL` |
| Boolean | `VT_BOOL` |
| String | `VT_BSTR` |
| Negative integer | `VT_I8` |
| Non-negative integer | `VT_UI8` |
| Floating-point number | `VT_R8` |
| Object | `VT_DISPATCH` exposing `IJsonObject` |
| Array | `VT_DISPATCH` exposing `IJsonArray` |

Objects support key-based item access, a count, and `IEnumVARIANT` enumeration of their keys. Arrays support zero-based indexed item access, a count, and `IEnumVARIANT` enumeration of their values. Objects and arrays can be nested in any combination.

Parser, object, and array COM objects expose `IAgileObject`; their public automation interfaces also expose `IDispatch` and `ISupportErrorInfo`.

JSON syntax errors reported by `jsoncons` are returned as `DISP_E_EXCEPTION` with error information. Duplicate object keys return `DISP_E_BADINDEX`, and invalid array indexes return `E_INVALIDARG`; other failures return their corresponding COM HRESULT. Parsed objects and arrays are read-only.

The public COM contracts are defined in `JsonComObject/JsonComObject.idl`. The DLL is implemented with C++23 modules and ATL, and parser functionality uses `jsoncons`.

## Build and test

The project requires Windows, Visual Studio/MSBuild with the ATL toolchain, the `v145` platform toolset, and Windows SDK `10.0.26100.0`. Dependencies are managed through the repository's `vcpkg.json` manifest.

Build the x64 Release configuration from the repository root:

```powershell
msbuild /m /p:Platform=x64 /p:Configuration=Release .
```

Run the Boost.Test executable from its output directory so registration-free COM activation can load the DLL and manifest:

```powershell
Set-Location x64\Release
.\JsonComObject.Test.exe
```

Both `x64` and `Win32` configurations are defined. `JsonComObject.Setup` is an Advanced Installer packaging project and is not part of the normal solution build.

The GitHub Actions workflow builds and tests the `x64` Release configuration, then builds and uploads an MSI installer. The Advanced Installer project is exercised in CI rather than by the normal solution build.

## Test coverage

The Boost.Test suite covers type-library loading, COM interface exposure, scalar parsing, nested objects and arrays, item access, key/value enumeration, and malformed object and array input. The current test run is reported by the MSBuild workflow badge above.
