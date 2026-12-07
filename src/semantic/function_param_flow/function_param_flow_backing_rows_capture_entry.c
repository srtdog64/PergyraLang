#include "function_param_flow_backing_rows_capture_shared.h"

bool function_param_flow_backing_rows_capture(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, FunctionParamFlowInputCapture capture, void *user)
{
    return function_param_flow_backing_rows_capture_target(store, decl,
        ROWS_CAPTURE_ALL, SIZE_MAX, capture, user);
}

bool function_param_flow_declared_result_rows_capture(
    FunctionParamFlowSummaryStore *store, ASTNode *decl,
    FunctionParamFlowInputCapture capture, void *user)
{
    return function_param_flow_backing_rows_capture_target(store, decl,
        ROWS_CAPTURE_DECLARED_RESULT, SIZE_MAX, capture, user);
}

bool function_param_flow_backing_rows_current(FunctionParamFlowSummaryStore *store, ASTNode *decl)
{
    return function_param_flow_backing_rows_capture(store, decl, NULL, NULL);
}

bool function_param_flow_backing_frame_current(
    FunctionParamFlowSummaryStore *store, ASTNode *decl, size_t formal)
{
    return function_param_flow_backing_rows_capture_target(store, decl,
        ROWS_CAPTURE_FORMAL, formal, NULL, NULL);
}

bool function_param_flow_declared_result_rows_current(
    FunctionParamFlowSummaryStore *store, ASTNode *decl)
{
    return function_param_flow_declared_result_rows_capture(
        store, decl, NULL, NULL);
}
