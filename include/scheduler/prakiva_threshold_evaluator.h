#pragma once
#include "scheduler/prakiva_policy_evaluator.h"
namespace prakiva {
class ThresholdRulesEvaluator final : public IPolicyEvaluator {
public:
    const char *policyType() const override { return "threshold_rules"; }
    PolicyEvaluationResult evaluate(JsonVariantConst policyData,
        const PolicyEvaluationContext &context,
        const EvaluatorState &previousState) const override;
};
}
