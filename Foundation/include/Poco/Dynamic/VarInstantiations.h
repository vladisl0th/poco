//
// VarInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarInstantiations
//
// Declares the explicit instantiations of the holders of std::vector, std::list and
// std::deque of Var in Foundation, so that every user of Var.h uses them instead of
// instantiating its own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarInstantiations_INCLUDED
#define Foundation_VarInstantiations_INCLUDED


#include "Poco/Dynamic/Var.h"
#include <deque>
#include <list>
#include <vector>


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class VarHolderImpl<std::vector<Var>>;
extern template class VarHolderImpl<std::list<Var>>;
extern template class VarHolderImpl<std::deque<Var>>;

#else

extern template class Foundation_API VarHolderImpl<std::vector<Var>>;
extern template class Foundation_API VarHolderImpl<std::list<Var>>;
extern template class Foundation_API VarHolderImpl<std::deque<Var>>;

#endif
#endif


} // namespace Poco::Dynamic


#endif // Foundation_VarInstantiations_INCLUDED
