//
// AnyInstantiations.h
//
// Library: Foundation
// Package: Core
// Module:  AnyInstantiations
//
// Declares the explicit instantiations of the holders of Any in Foundation, so that
// every user of Any.h uses them instead of instantiating its own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_AnyInstantiations_INCLUDED
#define Foundation_AnyInstantiations_INCLUDED


#include "Poco/Any.h"
#include "Poco/DateTime.h"
#include "Poco/LocalDateTime.h"
#include "Poco/Timestamp.h"
#include "Poco/UUID.h"
#include <string>


namespace Poco {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
// The declarations need the complete value types, hence the includes of DateTime,
// LocalDateTime, Timestamp and UUID.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class Any::Holder<bool>;
extern template class Any::Holder<char>;
extern template class Any::Holder<signed char>;
extern template class Any::Holder<unsigned char>;
extern template class Any::Holder<wchar_t>;
extern template class Any::Holder<char8_t>;
extern template class Any::Holder<char16_t>;
extern template class Any::Holder<char32_t>;
extern template class Any::Holder<short>;
extern template class Any::Holder<unsigned short>;
extern template class Any::Holder<int>;
extern template class Any::Holder<unsigned>;
extern template class Any::Holder<long>;
extern template class Any::Holder<unsigned long>;
extern template class Any::Holder<long long>;
extern template class Any::Holder<unsigned long long>;
extern template class Any::Holder<float>;
extern template class Any::Holder<double>;
extern template class Any::Holder<long double>;
extern template class Any::Holder<std::string>;
extern template class Any::Holder<std::wstring>;
extern template class Any::Holder<std::u8string>;
extern template class Any::Holder<std::u16string>;
extern template class Any::Holder<std::u32string>;
extern template class Any::Holder<DateTime>;
extern template class Any::Holder<LocalDateTime>;
extern template class Any::Holder<Timestamp>;
extern template class Any::Holder<UUID>;

#else

extern template class Foundation_API Any::Holder<bool>;
extern template class Foundation_API Any::Holder<char>;
extern template class Foundation_API Any::Holder<signed char>;
extern template class Foundation_API Any::Holder<unsigned char>;
extern template class Foundation_API Any::Holder<wchar_t>;
extern template class Foundation_API Any::Holder<char8_t>;
extern template class Foundation_API Any::Holder<char16_t>;
extern template class Foundation_API Any::Holder<char32_t>;
extern template class Foundation_API Any::Holder<short>;
extern template class Foundation_API Any::Holder<unsigned short>;
extern template class Foundation_API Any::Holder<int>;
extern template class Foundation_API Any::Holder<unsigned>;
extern template class Foundation_API Any::Holder<long>;
extern template class Foundation_API Any::Holder<unsigned long>;
extern template class Foundation_API Any::Holder<long long>;
extern template class Foundation_API Any::Holder<unsigned long long>;
extern template class Foundation_API Any::Holder<float>;
extern template class Foundation_API Any::Holder<double>;
extern template class Foundation_API Any::Holder<long double>;
extern template class Foundation_API Any::Holder<std::string>;
extern template class Foundation_API Any::Holder<std::wstring>;
extern template class Foundation_API Any::Holder<std::u8string>;
extern template class Foundation_API Any::Holder<std::u16string>;
extern template class Foundation_API Any::Holder<std::u32string>;
extern template class Foundation_API Any::Holder<DateTime>;
extern template class Foundation_API Any::Holder<LocalDateTime>;
extern template class Foundation_API Any::Holder<Timestamp>;
extern template class Foundation_API Any::Holder<UUID>;

#endif
#endif


} // namespace Poco


#endif // Foundation_AnyInstantiations_INCLUDED
