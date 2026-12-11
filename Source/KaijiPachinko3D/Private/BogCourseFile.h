#pragma once

#include "CoreMinimal.h"

struct FBogCustomCourse;

namespace BogCourseFile
{
inline constexpr const TCHAR* Extension = TEXT("bogcourse");

// A cancelled dialog returns false with no error.
bool ChoosePath(const void* ParentWindow, bool bSave, const FString& SuggestedName, FString& Path, FText& Error);
bool Write(const FBogCustomCourse& Course, const FString& Path, FText& Error);
bool Read(const FString& Path, FBogCustomCourse& Course, FText& Error);
}
