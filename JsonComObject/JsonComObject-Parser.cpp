// JsonComObject-Parser.cpp -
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
#include "resource.h"
#include <Windows.h>
#include <algorithm>
#include <atlbase.h>
#include <atlcom.h>
#include <atlcomcli.h>
#include <atlconv.h>
#include <atldef.h>
#include <atlexcept.h>
#include <cstdint>
#include <exception>
#include <gsl/narrow>
#include <jsoncons/basic_json.hpp>
#include <jsoncons/json_cursor.hpp>
#include <jsoncons/json_exception.hpp>
#include <jsoncons/staj_event.hpp>
#include <jsoncons/utility/byte_string.hpp>
#include <mutex>
#include <string>
#include <string_view>
#include <strsafe.h>
#include <unordered_map>
#include <utility>
#include <vector>
#include <wil/result_macros.h>

using ATL::CA2W;
using ATL::CAtlException;
using ATL::CComBSTR;
using ATL::CComPtr;
using ATL::CComVariant;
using jsoncons::byte_string_view;
using jsoncons::json_exception;
using jsoncons::staj_events;
using jsoncons::wjson;
using jsoncons::wjson_string_cursor;
using std::bad_alloc;
using std::equal_to;
using std::exception;
using std::hash;
using std::int64_t;
using std::move;
using std::mutex;
using std::scoped_lock;
using std::size_t;
using std::unordered_map;
using std::wstring;
using std::wstring_view;
using std::uint64_t;
using std::vector;


export module JsonComObject:Parser;

import :Array;
import :Object;

namespace JsonComObject
{

export class ATL_NO_VTABLE CJsonParser
    : public ATL::CComObjectRootEx<ATL::CComMultiThreadModel>,
      public ATL::CComCoClass<CJsonParser, &CLSID_JsonParser>,
      public ATL::IDispatchImpl<IJsonParser, &IID_IJsonParser, &LIBID_JsonComObjectLib, 1, 0>,
      public ATL::ISupportErrorInfoImpl<&IID_IJsonParser>,
      public IAgileObject
{
    using Base = ATL::CComObjectRootEx<ATL::CComMultiThreadModel>;

    BEGIN_COM_MAP(CJsonParser)
        COM_INTERFACE_ENTRY(IJsonParser)
        COM_INTERFACE_ENTRY(IDispatch)
        COM_INTERFACE_ENTRY(ISupportErrorInfo)
        COM_INTERFACE_ENTRY(IAgileObject)
    END_COM_MAP()

    DECLARE_PROTECT_FINAL_CONSTRUCT()
    DECLARE_OBJECT_DESCRIPTION("JSON Parser Object 1.0")
    DECLARE_REGISTRY_RESOURCEID(IDR_JSONPARSER)

public:
    CJsonParser() = default;

protected:
    virtual ~CJsonParser() noexcept = default;


    auto ParseJsonValue(wjson_string_cursor &cursor) const -> CComVariant
    {
        if (cursor.done())
        {
            return {};
        }

        using enum staj_events;
        switch (const auto &cur = cursor.current(); cur.event_type())
        {
        case string_value:
        case key:
            return this->ParseStringValue(cursor);
#if 0 // byte_string not supported in this implementation
        case byte_string_value: {
            const auto sv = cur.get<byte_string_view>();
            const auto bstr = CComBSTR(gsl::narrow<int>(sv.size()), reinterpret_cast<LPCSTR>(sv.data()));
            cursor.next();
            return bstr;
        }
#endif
        case null_value:
            return this->ParseNullValue(cursor);
        case bool_value:
            return this->ParseBoolValue(cursor);
        case int64_value:
            return this->ParseInt64Value(cursor);
        case uint64_value:
            return this->ParseUint64Value(cursor);
        case double_value:
            return this->ParseDoubleValue(cursor);
        case begin_object:
            return this->ParseObject(cursor);
        case begin_array:
            return this->ParseArray(cursor);
        default:
            THROW_HR_MSG(E_NOTIMPL, "Not implemented yet.");
        }
    }

private:
    /// @brief Parses the current JSON token as a string and returns the parsed value as a variant.
    ///
    /// @param[in,out] cursor A JSON cursor positioned at the current token; it must not be at the end and must
    /// reference a string value.
    /// @return A CComVariant containing the parsed value of VT_BSTR type.
    /// @throws wil::ResultException(E_UNEXPECTED) if the cursor is at the end or the current token is not a string
    /// value.
    auto ParseStringValue(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != string_value && cur.event_type() != key);

        const auto sv = cur.get<wstring_view>();
        const auto bstr = CComBSTR(gsl::narrow<int>(sv.size()), sv.data());
        cursor.next();
        return CComVariant(bstr);
    }

    auto ParseNullValue(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != null_value);

        cursor.next();
        return CComVariant(VARIANT{VT_NULL});
    }

    auto ParseBoolValue(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != bool_value);

        const auto b = cur.get<bool>();
        cursor.next();
        return CComVariant(b);
    }

    /// @brief Parses the current JSON token as a signed 64-bit integer and returns the parsed value as a variant.
    /// 
    /// @param[in,out] cursor A JSON cursor positioned at the current token; it must not be at the end and must
    /// reference an int64 value.
    /// @return A CComVariant containing the parsed value of VT_I8 type.
    /// @throws wil::ResultException(E_UNEXPECTED) if the cursor is at the end or the current token is not an int64 value.
    auto ParseInt64Value(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != int64_value);

        const auto n = cur.get<int64_t>();
        cursor.next();
        return CComVariant(n);
    }

    /// @brief Parses the current JSON token as an unsigned 64-bit integer and returns the parsed value as a variant.
    ///
    /// @param[in,out] cursor A JSON cursor positioned at the current token; it must not be at the end and must
    /// reference a uint64 value.
    /// @return A CComVariant containing the parsed value of VT_UI8 type.
    /// @throws wil::ResultException(E_UNEXPECTED) if the cursor is at the end or the current token is not a uint64
    /// value.
    auto ParseUint64Value(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != uint64_value);

        const auto n = cur.get<uint64_t>();
        cursor.next();
        return CComVariant(n);
    }

    /// @brief Parses the current JSON token as a double and returns the parsed value as a variant.
    ///
    /// @param[in,out] cursor A JSON cursor positioned at the current token; it must not be at the end and must
    /// reference a double value.
    /// @return A CComVariant containing the parsed value of VT_R8 type.
    /// @throws wil::ResultException(E_UNEXPECTED) if the cursor is at the end or the current token is not a double
    /// value.
    auto ParseDoubleValue(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        const auto &cur = cursor.current();
        THROW_HR_IF(E_UNEXPECTED, cur.event_type() != double_value);

        const auto n = cur.get<double>();
        cursor.next();
        return CComVariant(n);
    }

    auto ParseObject(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        THROW_HR_IF(E_UNEXPECTED, cursor.current().event_type() != begin_object);

        cursor.next();
        THROW_HR_IF(E_FAIL, cursor.done());

        auto keys = CJsonObject::KeysType();
        auto values = CJsonObject::ValueMapType();
        while (cursor.current().event_type() != end_object)
        {
            auto key = this->ParseJsonValue(cursor);
            THROW_IF_FAILED(key.ChangeType(VT_BSTR));
            THROW_HR_IF(E_UNEXPECTED, V_VT(&key) != VT_BSTR);
            keys.push_back(key);
            THROW_HR_IF(E_FAIL, cursor.done());

            auto key_str = wstring(V_BSTR(&key), ::SysStringLen(V_BSTR(&key)));
            auto [iter, inserted] = values.try_emplace(move(key_str), this->ParseJsonValue(cursor));
            THROW_HR_IF(DISP_E_BADINDEX, !inserted);
            THROW_HR_IF(E_FAIL, cursor.done());
        }
        cursor.next();

        auto object = CComPtr<IJsonObject>();
        THROW_IF_FAILED(CJsonObject::CreateInstance(nullptr, &object));

        const auto &com_object = dynamic_cast<CJsonObject *>(static_cast<IJsonObject *>(object));
        THROW_HR_IF_NULL(E_UNEXPECTED, com_object);
        com_object->SetKeys(move(keys));
        com_object->SetValues(move(values));

        return CComVariant(object);
    }

    auto ParseArray(wjson_string_cursor &cursor) const -> CComVariant
    {
        THROW_HR_IF(E_UNEXPECTED, cursor.done());

        using enum staj_events;
        THROW_HR_IF(E_UNEXPECTED, cursor.current().event_type() != begin_array);

        cursor.next();
        THROW_HR_IF(E_FAIL, cursor.done());

        auto items = CJsonArray::ItemsType();
        while (cursor.current().event_type() != end_array)
        {
            items.push_back(this->ParseJsonValue(cursor));
            THROW_HR_IF(E_FAIL, cursor.done());
        }
        cursor.next();

        auto array = CComPtr<IJsonArray>();
        THROW_IF_FAILED(CJsonArray::CreateInstance(nullptr, &array));

        const auto &com_array = dynamic_cast<CJsonArray *>(static_cast<IJsonArray *>(array));
        THROW_HR_IF_NULL(E_UNEXPECTED, com_array);
        com_array->SetItems(move(items));

        return CComVariant(array);
    }


public:
    auto ParseJson(const BSTR json_str, VARIANT *const result) noexcept -> HRESULT override
    {
        RETURN_HR_IF_NULL(E_POINTER, result);
        RETURN_HR_IF_NULL(E_POINTER, json_str);

        try
        {
            auto cursor = wjson_string_cursor(json_str);
            auto root_value = this->ParseJsonValue(cursor);

            ::VariantInit(result);
            RETURN_IF_FAILED(root_value.Detach(result));
            return S_OK;
        }
        catch (const json_exception &ex)
        {
            auto cei = CComPtr<ICreateErrorInfo>();
            RETURN_IF_FAILED(::CreateErrorInfo(&cei));
            RETURN_IF_FAILED(cei->SetGUID(IID_IJsonParser));
            RETURN_IF_FAILED(cei->SetSource(CComBSTR(OLESTR("JsonComObject.JsonParser"))));
            RETURN_IF_FAILED(cei->SetDescription(CA2W(ex.what())));
            
            auto ei = CComPtr<IErrorInfo>();
            RETURN_IF_FAILED(cei->QueryInterface(&ei));
            RETURN_IF_FAILED(::SetErrorInfo(0, ei));

            RETURN_HR(DISP_E_EXCEPTION);
        }
        catch (const CAtlException &ex)
        {
            return ex.m_hr;
        }
        catch (const wil::ResultException &ex)
        {
            return ex.GetErrorCode();
        }
        catch (const bad_alloc &)
        {
            RETURN_HR(E_OUTOFMEMORY);
        }
        catch (const exception &ex)
        {
            RETURN_HR_MSG(E_UNEXPECTED, "%hs", ex.what());
        }
        catch (...)
        {
            RETURN_HR(E_UNEXPECTED);
        }
    }
};

OBJECT_ENTRY_AUTO(CLSID_JsonParser, CJsonParser)

}  // namespace JsonComObject
