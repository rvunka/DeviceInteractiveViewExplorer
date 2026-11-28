// Copyright (c) 2026. All Rights Reserved.
#pragma once
/** Unit-test access to native algorithms, deliberately bypassing VM/command entry points.
 * Never instantiated or shipped. End-to-end mutation authority is tested separately.
 */
namespace DIVEGeometryTests
{
template <class T> struct TNativeAccess : T
{
	static auto Execute()
	{
		return &TNativeAccess::Execute_Implementation;
	}
	static auto Begin()
	{
		return &TNativeAccess::BeginInteraction_Implementation;
	}
	static auto Update()
	{
		return &TNativeAccess::UpdateInteraction_Implementation;
	}
	static auto End()
	{
		return &TNativeAccess::EndInteraction_Implementation;
	}
};
template <class T, class C> auto Execute(T *Action, const C &Context)
{
	return (Action->*TNativeAccess<T>::Execute())(Context);
}
template <class T, class C> auto Begin(T *Action, const C &Context)
{
	return (Action->*TNativeAccess<T>::Begin())(Context);
}
template <class T, class C> void Update(T *Action, const C &Context)
{
	(Action->*TNativeAccess<T>::Update())(Context);
}
template <class T> void End(T *Action, bool Commit)
{
	(Action->*TNativeAccess<T>::End())(Commit);
}
} // namespace DIVEGeometryTests
