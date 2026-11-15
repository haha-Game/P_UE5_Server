#pragma once
#include "CoreMinimal.h"
#include "Mcp/McpTypes.h"
#include "ExecutePythonTool.generated.h"

USTRUCT(meta=(McpTool="execute_python"))
struct FExecutePythonTool : public FMcpTool
{
	GENERATED_BODY()
	UPROPERTY(meta=(ToolParam="code", Required, Description="Python code executed in the S1 editor"))
	FString Code;
	UPROPERTY(meta=(ToolParam="purpose", Required, Description="Short description of the requested operation"))
	FString Purpose;
	virtual FString ToolDescription() const override
	{
		return TEXT("Execute Python in the S1 Unreal Editor. Import unreal; print concise results. Use editor APIs for assets. Inspect uncertain APIs at runtime. Use ScopedSlowTask with cancellation for long batches. Use ScopedEditorTransaction for reversible edits, not asset deletion. Errors can leave partial changes; no automatic rollback. Report actual verification.");
	}
	virtual FMcpResponse Execute() override;
private:
	FString ExtractOutput(const TArray<struct FPythonLogOutputEntry>& LogOutput) const;
};
