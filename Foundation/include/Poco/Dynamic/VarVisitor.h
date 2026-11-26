//
// VarVisitor.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarVisitor
//
// Definition of the VarVisitor class.
//
// Copyright (c) 2023, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarVisitor_INCLUDED
#define Foundation_VarVisitor_INCLUDED


#include "Poco/Dynamic/Var.h"
#include <concepts>
#include <functional>
#include <typeindex>
#include <unordered_map>
#include <utility>


namespace Poco::Details {


#ifndef POCO_DOC


using HandlerCaller = std::function<void(const Poco::Dynamic::Var&)>;


#endif // POCO_DOC


} // namespace Poco::Details


namespace Poco::Dynamic {


class Foundation_API Visitor
	/// VarVisitor class.
{
public:
	template <typename T, typename F>
		requires std::invocable<F&, const T&>
	[[nodiscard]] bool addHandler(F handler)
		/// Add handler for specific type T which holds in Var.
		/// The handler is anything that can be invoked with a const T&:
		/// a lambda, a function object, a std::function or a function pointer.
		/// A copy of it is stored.
		/// Returns true if handler was added, false if there is a handler for T already.
	{
		static_assert(std::copy_constructible<F>, "addHandler() requires a copy constructible handler");
		auto result = _handlers.emplace(std::type_index(typeid(T)),
			Details::HandlerCaller([handler = std::move(handler)](const Poco::Dynamic::Var& x) mutable
			{
				std::invoke(handler, x.extract<T>());
			}));
		return result.second;
	}

	bool visit(const Poco::Dynamic::Var& x) const;
		/// Find handler for held type and if it exists call handler.
		/// Returns true if handler was found othrewise returns false.

private:
	std::unordered_map<std::type_index, Details::HandlerCaller> _handlers;
};


} // namespace Poco::Dynamic


#endif // Foundation_VarVisitor_INCLUDED
