#include "Tools/ExecutePythonTool.h"
#include "IPythonScriptPlugin.h"
#include "PythonScriptTypes.h"
#include "Editor.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(ExecutePythonTool)

FMcpResponse FExecutePythonTool::Execute()
{
	// Code는 McpBridge가 ToolParam UPROPERTY에 자동 설정합니다
	if (Code.IsEmpty())
	{
		return FMcpResponse::Failure(TEXT("Empty 'code' field"));
	}

	IPythonScriptPlugin* Python = IPythonScriptPlugin::Get();
	if (!Python || !Python->IsPythonAvailable())
	{
		return FMcpResponse::Failure(TEXT("Python is not available"));
	}

	// Scripts may use ScopedEditorTransaction for reversible edits.
	// Asset deletion can reset Undo, so do not wrap arbitrary scripts in a transaction.

	// ExecuteFile 모드: 코드를 임시 파일처럼 실행하여 여러 문(statement)을 지원합니다
	FPythonCommandEx Cmd;
	Cmd.Command = Code;
	Cmd.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile;

	// PythonScriptPlugin을 통해 코드를 실행합니다
	if (Python->ExecPythonCommandEx(Cmd))
	{
		return FMcpResponse::Success(ExtractOutput(Cmd.LogOutput));
	}

	// Python/file side effects cannot be rolled back automatically.
	
	return FMcpResponse::Failure(Cmd.CommandResult + TEXT("\n") + ExtractOutput(Cmd.LogOutput) + TEXT("\nPartial changes may remain; no automatic rollback."));
}

FString FExecutePythonTool::ExtractOutput(const TArray<struct FPythonLogOutputEntry>& LogOutput) const
{
	FString Result;

	for (const FPythonLogOutputEntry& Entry : LogOutput)
	{
		if (!Entry.Output.IsEmpty())
		{
			if (!Result.IsEmpty())
			{
				Result += TEXT("\n");
			}
			
			Result += Entry.Output;
		}
	}

	return Result;
}
