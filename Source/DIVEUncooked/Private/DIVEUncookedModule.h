// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "Modules/ModuleInterface.h"

class FDIVEUncookedModule : public IModuleInterface
{
public:
  virtual void StartupModule() override;
  virtual bool SupportsDynamicReloading() override
  {
	  return false;
  }
	virtual void ShutdownModule() override;
};
