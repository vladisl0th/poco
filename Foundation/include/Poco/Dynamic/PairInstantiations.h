//
// PairInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  PairInstantiations
//
// Declares the explicit instantiations of the predefined Pair types and their holders
// in Foundation, so that every user of Pair.h uses them instead of instantiating its
// own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_PairInstantiations_INCLUDED
#define Foundation_PairInstantiations_INCLUDED


#include "Poco/Dynamic/Pair.h"
#include <string>


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class Pair<std::string>;
extern template class Pair<int>;

extern template class VarHolderImpl<Pair<std::string>>;
extern template class VarHolderImpl<Pair<int>>;

#else

extern template class Foundation_API Pair<std::string>;
extern template class Foundation_API Pair<int>;

extern template class Foundation_API VarHolderImpl<Pair<std::string>>;
extern template class Foundation_API VarHolderImpl<Pair<int>>;

#endif
#endif


} // namespace Poco::Dynamic


#endif // Foundation_PairInstantiations_INCLUDED
