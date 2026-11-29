// JsonComObject-Object.cpp -
// Copyright © 2026 Kaz Nishimura

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and /or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// SPDX-License-Identifier: MIT

module;

#include "pch.h"

#include "JsonComObject_i.h"
#include <Windows.h>
#include <algorithm>
#include <atlbase.h>
#include <atlcom.h>
#include <atlcomcli.h>
#include <atldef.h>
#include <functional>
#include <gsl/narrow>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <strsafe.h>
#include <unordered_map>
#include <utility>
#include <vector>
#include <wil/result_macros.h>

using ATL::CComBSTR;
using ATL::CComCoClass;
using ATL::CComMultiThreadModel;
using ATL::CComObjectRootEx;
using ATL::CComPtr;
using ATL::CComVariant;
using ATL::IDispatchImpl;
using ATL::IEnumOnSTLImpl;
using ATL::ISupportErrorInfoImpl;
using ATL::_Copy;
using std::equal_to;
using std::hash;
using std::move;
using std::mutex;
using std::out_of_range;
using std::scoped_lock;
using std::size_t;
using std::unordered_map;
using std::vector;
using std::wstring;
using std::wstring_view;


export module JsonComObject:Object;

namespace JsonComObject
{

export struct StringHash : ::std::hash<wstring_view>
{
    using is_transparent = void;
};

export class ATL_NO_VTABLE CJsonObjectEnumerator
    : public CComObjectRootEx<CComMultiThreadModel>,
      public CComCoClass<CJsonObjectEnumerator>,
      public IEnumOnSTLImpl<IEnumVARIANT, &IID_IEnumVARIANT, VARIANT, _Copy<VARIANT>, vector<CComVariant>>,
      public IAgileObject
{
    using Base = CComObjectRootEx<CComMultiThreadModel>;
    BEGIN_COM_MAP(CJsonObjectEnumerator)
        COM_INTERFACE_ENTRY(IEnumVARIANT)
        COM_INTERFACE_ENTRY(IAgileObject)
    END_COM_MAP()

    DECLARE_PROTECT_FINAL_CONSTRUCT()
    DECLARE_OBJECT_DESCRIPTION("JSON Object Object 1.0")
    DECLARE_NO_REGISTRY()

public:
    CJsonObjectEnumerator() = default;

protected:
    virtual ~CJsonObjectEnumerator() noexcept = default;
};

export class ATL_NO_VTABLE CJsonObject
    : public CComObjectRootEx<CComMultiThreadModel>,
      public CComCoClass<CJsonObject>,
      public IDispatchImpl<IJsonObject, &IID_IJsonObject, &LIBID_JsonComObjectLib, 1, 0>,
      public ISupportErrorInfoImpl<&IID_IJsonObject>,
      public IAgileObject
{
    using Base = CComObjectRootEx<CComMultiThreadModel>;

    BEGIN_COM_MAP(CJsonObject)
        COM_INTERFACE_ENTRY(IJsonObject)
        COM_INTERFACE_ENTRY(IDispatch)
        COM_INTERFACE_ENTRY(ISupportErrorInfo)
        COM_INTERFACE_ENTRY(IAgileObject)
    END_COM_MAP()

    DECLARE_PROTECT_FINAL_CONSTRUCT()
    DECLARE_OBJECT_DESCRIPTION("JSON Object Object 1.0")
    DECLARE_NO_REGISTRY()

public:
    CJsonObject() = default;

protected:
    virtual ~CJsonObject() noexcept = default;

public:
    constexpr auto &GetObjectMutex() & noexcept
    {
        return this->object_mutex;
    }

private:
    mutex object_mutex;


public:
    using KeysType = vector<CComVariant>;
    using ValueMapType = unordered_map<wstring, CComVariant, StringHash, equal_to<>>;

    constexpr auto &GetKeys() const & noexcept
    {
        return this->keys;
    }

    constexpr void SetKeys(KeysType new_keys) noexcept
    {
        auto lock = scoped_lock(this->GetObjectMutex());
        this->keys = move(new_keys);
    }

protected:
    constexpr auto &GetMutableKeys() & noexcept
    {
        return this->keys;
    }

public:
    constexpr auto &GetValues() const & noexcept
    {
        return this->values;
    }

    void SetValues(ValueMapType new_values) noexcept
    {
        auto lock = scoped_lock(this->GetObjectMutex());
        this->values = move(new_values);
    }

private:
    KeysType keys;
    ValueMapType values;

public:
    auto get_Item(const BSTR key, VARIANT *const result) -> HRESULT override
    {
        auto lock = scoped_lock(this->GetObjectMutex());
        RETURN_HR_IF_NULL(E_POINTER, key);
        RETURN_HR_IF_NULL(E_POINTER, result);

        auto found = this->GetValues().find(wstring_view(key, ::SysStringLen(key)));
        if (found == this->GetValues().end())
        {
            RETURN_HR(DISP_E_BADINDEX);
        }

        ::VariantInit(result);
        RETURN_IF_FAILED(::VariantCopy(result, &found->second));
        return S_OK;
    }

    auto get__NewEnum(IEnumVARIANT **const result) -> HRESULT override
    {
        auto lock = scoped_lock(this->GetObjectMutex());
        RETURN_HR_IF_NULL(E_POINTER, result);
        
        auto enumerator = CComPtr<IEnumVARIANT>();
        RETURN_IF_FAILED(CJsonObjectEnumerator::CreateInstance(nullptr, &enumerator));

        const auto &com_enumerator = dynamic_cast<CJsonObjectEnumerator *>(static_cast<IEnumVARIANT *>(enumerator));
        RETURN_HR_IF_NULL(E_UNEXPECTED, com_enumerator);
        RETURN_IF_FAILED(com_enumerator->Init(this->GetUnknown(), this->GetMutableKeys()));

        *result = enumerator.Detach();
        return S_OK;
    }

    auto get_Count(LONG *const result) -> HRESULT override
    {
        auto lock = scoped_lock(this->GetObjectMutex());
        RETURN_HR_IF_NULL(E_POINTER, result);

        try
        {
            *result = gsl::narrow<LONG>(this->values.size());
            return S_OK;
        }
        catch (const gsl::narrowing_error &ex)
        {
            RETURN_HR_MSG(E_UNEXPECTED, "%hs", ex.what());
        }
    }
};

} // namespace JsonComObject
