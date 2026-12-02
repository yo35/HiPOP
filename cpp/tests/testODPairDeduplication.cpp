#include "helpers.h"
#include "sample_graphs.h"

#include <hipop/create.h>
#include <hipop/graph.h>
#include <hipop/graph_path.h>
#include <hipop/shortest_path.h>

#include <iostream>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

using namespace hipop;


/**
 * Base case: some origin-destination pairs are identical, some are distinct,
 * and all auxiliary parameters are the same.
 */
static void testBaseCase() {
    std::cout << "TEST CASE Base case" << std::endl;

    OrientedGraph G = simple_graph(false);
    std::unordered_map<std::string, std::string> labelToCostFamily = {{"CarLayer", "CAR"}};

    auto paths = parallelDijkstra(
        G,
        {"A", "B", "A", "A", "A", "B"},
        {"E", "F", "I", "E", "I", "F"},
        std::vector<std::unordered_map<std::string, std::string>>(6, labelToCostFamily),
        "time",
        2
    );

    const PathCost expectedAE = {makePath(G, {"A_D", "D_E"}), 8};
    const PathCost expectedBF = {makePath(G, {"B_C", "C_F"}), 5.5};

    assertTrue(paths.size() == 6, "Expected exactly 6 results");
    assertEqualPaths(paths[0], expectedAE, "Wrong path #0 (A -> E)");
    assertEqualPaths(paths[1], expectedBF, "Wrong path #1 (B -> F)");
    assertEqualPaths(paths[2], std::nullopt, "Wrong path #2 (A -> I)");
    assertEqualPaths(paths[3], expectedAE, "Wrong path #3 (A -> E)");
    assertEqualPaths(paths[4], std::nullopt, "Wrong path #4 (A -> I)");
    assertEqualPaths(paths[5], expectedBF, "Wrong path #5 (B -> F)");
}


/**
 * Origin-destination pairs that differ from each other only by their respective `labelToCostFamily`
 * must not be considered as identical.
 */
static void testDistinctLabelToCostFamily() {
    std::cout << "TEST CASE Distinct label to cost family" << std::endl;

    // The shortest path from A to C is through B for cars, and direct for trucks.
    //
    //         1 / 5
    //    A --------> B
    //     \          |
    //      \         | 1 / 5       Costs are given as: car / truck
    //       \        v
    //        ------> C
    //         4 / 4
    //
    OrientedGraph G;
    G.AddNode("A", 0, 0);
    G.AddNode("B", 1, 0);
    G.AddNode("C", 1, 1);
    G.AddLink("A_B", "A", "B", 1, {{"CAR", {{"time", 1}}}, {"TRUCK", {{"time", 5}}}}, "RoadLayer");
    G.AddLink("B_C", "B", "C", 1, {{"CAR", {{"time", 1}}}, {"TRUCK", {{"time", 5}}}}, "RoadLayer");
    G.AddLink("A_C", "A", "C", 1, {{"CAR", {{"time", 4}}}, {"TRUCK", {{"time", 4}}}}, "RoadLayer");

    std::unordered_map<std::string, std::string> car = {{"RoadLayer", "CAR"}};
    std::unordered_map<std::string, std::string> truck = {{"RoadLayer", "TRUCK"}};

    auto paths = parallelDijkstra(
        G,
        {"A", "A"},
        {"C", "C"},
        {car, truck},
        "time",
        2
    );

    assertTrue(paths.size() == 2, "Expected exactly 2 results");
    assertEqualPaths(paths[0], PathCost{makePath(G, {"A_B", "B_C"}), 2}, "Wrong path for car");
    assertEqualPaths(paths[1], PathCost{makePath(G, {"A_C"}), 4}, "Wrong path for truck");
}


/**
 * Origin-destination pairs that differ from each other only by their respective cost metrics
 * must not be considered as identical.
 */
static void testDistinctCostMetrics() {
    std::cout << "TEST CASE Distinct cost metrics" << std::endl;

    OrientedGraph G = graph_with_special_cost_values();
    std::unordered_map<std::string, std::string> labelToCostFamily = {{"CarLayer", "CAR"}};

    auto paths = parallelDijkstraHeterogeneousCosts(
        G,
        {"A", "A"},
        {"C", "C"},
        {labelToCostFamily, labelToCostFamily},
        {"time", "generalized_cost"},
        2
    );

    assertTrue(paths.size() == 2, "Expected exactly 2 results");
    assertEqualPaths(paths[0], PathCost{makePath(G, {"A_B", "B_C"}), 1}, "Wrong path for time");
    assertEqualPaths(paths[1], PathCost{makePath(G, {"A_C"}), 2.5}, "Wrong path for generalized cost");
}


/**
 * Origin-destination pairs that differ from each other only by their respective `accessibleLinkLabels`
 * must not be considered as identical.
 */
static void testDistinctAccessibleLinkLabels() {
    std::cout << "TEST CASE Distinct accessible link labels" << std::endl;

    OrientedGraph G = simple_graph(true);
    std::unordered_map<std::string, std::string> labelToCostFamily = {{"CarLayer", "CAR"}, {"BusLayer", "BUS"}};
    setstring carOnly = {"CarLayer"};
    setstring carAndBus = {"CarLayer", "BusLayer"};

    auto paths = parallelDijkstra(
        G,
        {"A", "A"},
        {"E", "E"},
        {labelToCostFamily, labelToCostFamily},
        "time",
        2,
        {carOnly, carAndBus}
    );

    assertTrue(paths.size() == 2, "Expected exactly 2 results");
    assertEqualPaths(paths[0], PathCost{makePath(G, {"A_D", "D_E"}), 8}, "Wrong path for car-only");
    assertEqualPaths(paths[1], PathCost{makePath(G, {"A_E"}), 7}, "Wrong path for car+bus");
}


/**
 * Distinct origin-destination pairs must not be considered as identical
 * if the concatenation of their node IDs happens to be the same.
 *
 * Remark: origin/destination deduplication used to rely on string concatenation
 * to build a unique key for each origin-destination pair. Don't do that!
 * This test case ensures that this approach is not used anymore.
 */
static void testAmbiguousNodeIdConcatenation() {
    std::cout << "TEST CASE Ambiguous node ID concatenation" << std::endl;

    OrientedGraph G = makeManhattan(12, 1);
    std::unordered_map<std::string, std::string> labelToCostFamily = {{"", "PersonalCar"}};

    auto paths = parallelDijkstra(
        G,
        {"1", "12"},
        {"23", "3"}, // "1" + "23" == "12" + "3"
        {labelToCostFamily, labelToCostFamily},
        "length",
        2
    );

    // Just check that the paths are feasible and correspond to the expected origin-destination pairs,
    // to ensure that no node ID collision (due to string concatenation) has occurred during the deduplication process.
    assertTrue(paths.size() == 2, "Expected exactly 2 results");
    assertTrue(paths[0].has_value() && paths[1].has_value(), "Expected feasible paths");
    const OrientedGraphPath &path0 = paths[0]->first;
    const OrientedGraphPath &path1 = paths[1]->first;
    assertTrue(path0.origin()->id() == "1" && path0.destination()->id() == "23", "Wrong path for 1 -> 23");
    assertTrue(path1.origin()->id() == "12" && path1.destination()->id() == "3", "Wrong path for 12 -> 3");
}


int testODPairDeduplication(int, char**) {
    testBaseCase();
    testDistinctLabelToCostFamily();
    testDistinctCostMetrics();
    testDistinctAccessibleLinkLabels();
    testAmbiguousNodeIdConcatenation();
    std::cout << "DONE" << std::endl;
    return 0;
}
