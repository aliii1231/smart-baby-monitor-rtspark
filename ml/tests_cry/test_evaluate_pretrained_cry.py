import unittest

from ml.evaluate_pretrained_cry import (
    CANDIDATE_THRESHOLDS,
    choose_exploratory_threshold,
    confusion_metrics,
    score_distribution,
)


class PretrainedCryEvaluationTests(unittest.TestCase):
    def test_confusion_matrix_rows_are_truth_and_columns_prediction(self):
        records = [
            {"target": 20, "cry_score": 0.8},
            {"target": 20, "cry_score": 0.2},
            {"target": 10, "cry_score": 0.7},
            {"target": 10, "cry_score": 0.1},
        ]
        metrics = confusion_metrics(records, 0.5)
        self.assertEqual(
            metrics["matrix_true_rows_predicted_columns_noncry_cry"],
            [[1, 1], [1, 1]],
        )
        self.assertEqual((metrics["tn"], metrics["fp"], metrics["fn"], metrics["tp"]),
                         (1, 1, 1, 1))
        self.assertEqual(metrics["f1"], 0.5)

    def test_threshold_selection_uses_only_declared_candidates_and_breaks_ties_high(self):
        self.assertEqual(CANDIDATE_THRESHOLDS, (0.047, 0.05, 0.1, 0.5))
        records = [
            {"target": 10, "cry_score": 0.0},
            {"target": 10, "cry_score": 0.0},
        ]
        chosen = choose_exploratory_threshold(records)
        self.assertEqual(chosen["selected_threshold"], 0.5)
        self.assertIn("ties choose the higher threshold", chosen["selection_rule"])

    def test_distributions_include_binary_and_each_esc50_category(self):
        records = [
            {"target": 20, "label": "cry", "category": "crying_baby", "cry_score": 0.2},
            {"target": 10, "label": "non_cry", "category": "dog", "cry_score": 0.6},
        ]
        result = score_distribution(records)
        self.assertEqual(result["cry"]["count"], 1)
        self.assertEqual(result["non_cry"]["count"], 1)
        self.assertEqual(result["category:dog"]["percentiles"]["50"], 0.6)


if __name__ == "__main__":
    unittest.main()
