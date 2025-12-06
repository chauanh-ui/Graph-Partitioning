#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <random>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include <climits>

typedef int VertexId;

struct GraphInfo {
    std::string name;
    size_t vertices;
    size_t edges;
    bool directed;
    bool use_streaming;
};

class GraphPartitioner {
private:
    std::vector<std::pair<VertexId, VertexId>> edges;
    std::unordered_set<VertexId> vertices;
    std::unordered_map<VertexId, int> vertex_degree;
    GraphInfo graph_info;
    
public:
    bool readBinaryGraph(const char* filename, const GraphInfo& info) {
        graph_info = info;
        
        FILE* fin = fopen(filename, "rb");
        if (!fin) {
            fprintf(stderr, "Cannot open file: %s\n", filename);
            return false;
        }
        
        printf("Loading %s: %zu vertices, %zu edges, %s\n", 
               info.name.c_str(), info.vertices, info.edges,
               info.directed ? "directed" : "undirected");
        
        if (info.use_streaming) {
            // Streaming mode for large graphs - only collect vertices
            printf("Using streaming mode\n");
            edges.clear();
            vertices.clear();
            vertex_degree.clear();

            size_t edge_count = 0;
            size_t total_edges_to_process = info.directed ? info.edges : info.edges * 2;
            
            while (edge_count < total_edges_to_process) {
                VertexId src, dst;
                if (fread(&src, sizeof(src), 1, fin) == 0) break;
                if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                
                vertices.insert(src);
                vertices.insert(dst);
                vertex_degree[src]++;
                
                // For undirected graphs, we need to process both directions
                if (!info.directed) {
                    vertex_degree[dst]++;
                    edge_count++;
                }
                
                edge_count++;
                
                
                if (edge_count % 5000000 == 0) {
                    printf("  Processed %zu/%zu edges...\n", edge_count, total_edges_to_process);
                }
            }
        } else {
            // In-memory mode for small graphs
            edges.clear();
            vertices.clear();
            vertex_degree.clear();

            size_t total_edges_to_process = info.directed ? info.edges : info.edges * 2;
            edges.reserve(total_edges_to_process);
            
            for (size_t i = 0; i < info.edges; ++i) {
                VertexId src, dst;
                if (fread(&src, sizeof(src), 1, fin) == 0) break;
                if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                
                edges.push_back(std::make_pair(src, dst));
                vertices.insert(src);
                vertices.insert(dst);
                vertex_degree[src]++;
                
                if (!info.directed) {
                    // Add reverse edge for undirected graphs
                    edges.push_back(std::make_pair(dst, src));
                    vertex_degree[dst]++;
                }
            }
        }
        
        fclose(fin);
        printf("Loaded: %zu vertices\n", vertices.size());
        return true;
    }
    
    // Edge-Cut Partitioning
    std::vector<std::unordered_map<VertexId, int>> edgeCutPartition(int num_partitions) {
        printf("  Edge-Cut partitioning (%zu vertices)...\n", vertices.size());
        
        std::vector<std::unordered_map<VertexId, int>> partitions(num_partitions);
        
        // Balanced vertex assignment
        std::vector<VertexId> vertex_list(vertices.begin(), vertices.end());
        std::random_shuffle(vertex_list.begin(), vertex_list.end());
        
        for (size_t i = 0; i < vertex_list.size(); ++i) {
            partitions[i % num_partitions][vertex_list[i]] = 0; // master
        }
        
        return partitions;
    }
    
    // Compute edge statistics with streaming for large graphs
    void computeEdgeCutStatistics(const std::vector<std::unordered_map<VertexId, int>>& partitions, 
                                 const char* filename, int num_partitions, const std::string& output_name) {
        printf("  Computing edge statistics...\n");
        
        std::vector<int> master_vertices(num_partitions, 0);
        std::vector<int> total_vertices(num_partitions, 0);
        std::vector<int> replicated_edges(num_partitions, 0);
        std::vector<int> total_edges(num_partitions, 0);
        
        // Count masters and total vertices
        for (int i = 0; i < num_partitions; ++i) {
            total_vertices[i] = partitions[i].size();
            for (const auto& kv : partitions[i]) {
                if (kv.second == 0) master_vertices[i]++;
            }
        }
        
        // Create mirrors for edge-cut (this is the expensive part)
        std::vector<std::unordered_map<VertexId, int>> partitions_with_mirrors = partitions;
        
        if (graph_info.use_streaming) {
            // Streaming approach for large graphs
            FILE* fin = fopen(filename, "rb");
            if (!fin) return;
            
            size_t edge_count = 0;
            size_t total_edges_to_process = graph_info.directed ? graph_info.edges : graph_info.edges * 2;
            
            while (edge_count < total_edges_to_process) {
                VertexId src, dst;
                if (fread(&src, sizeof(src), 1, fin) == 0) break;
                if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                
                // Find partitions that have src/dst as masters
                std::vector<int> src_parts, dst_parts;
                for (int i = 0; i < num_partitions; ++i) {
                    auto it_src = partitions[i].find(src);
                    auto it_dst = partitions[i].find(dst);
                    
                    if (it_src != partitions[i].end() && it_src->second == 0) {
                        src_parts.push_back(i);
                    }
                    if (it_dst != partitions[i].end() && it_dst->second == 0) {
                        dst_parts.push_back(i);
                    }
                }
                
                // Add mirrors to ensure edges can be processed
                for (int p : src_parts) {
                    if (!partitions_with_mirrors[p].count(dst)) {
                        partitions_with_mirrors[p][dst] = 1; // mirror
                        total_vertices[p]++;
                    }
                }
                for (int p : dst_parts) {
                    if (!partitions_with_mirrors[p].count(src)) {
                        partitions_with_mirrors[p][src] = 1; // mirror
                        total_vertices[p]++;
                    }
                }
                
                edge_count++;

                // do the same thing with the reverse edge for undirected graphs
                if (!graph_info.directed) {
                    VertexId src_copy, dst_copy;
                    src_copy = dst;
                    dst_copy = src;
                    std::vector<int> src_parts, dst_parts;
                    for (int i = 0; i < num_partitions; ++i) {
                        auto it_src = partitions[i].find(src_copy);
                        auto it_dst = partitions[i].find(dst_copy);
                        
                        if (it_src != partitions[i].end() && it_src->second == 0) {
                            src_parts.push_back(i);
                        }
                        if (it_dst != partitions[i].end() && it_dst->second == 0) {
                            dst_parts.push_back(i);
                        }
                    }
                    
                    // Add mirrors to ensure edges can be processed
                    for (int p : src_parts) {
                        if (!partitions_with_mirrors[p].count(dst_copy)) {
                            partitions_with_mirrors[p][dst_copy] = 1; // mirror
                            total_vertices[p]++;
                        }
                    }
                    for (int p : dst_parts) {
                        if (!partitions_with_mirrors[p].count(src_copy)) {
                            partitions_with_mirrors[p][src_copy] = 1; // mirror
                            total_vertices[p]++;
                        }
                    }
                    edge_count++;
                }

                if (edge_count % 5000000 == 0) {
                    printf("    Processed %zu/%zu edges...\n", edge_count, total_edges_to_process);
                }
            }
            fclose(fin);
        } else {
            // In-memory approach for small graphs
            for (const auto& edge : edges) {
                VertexId src = edge.first;
                VertexId dst = edge.second;
                
                // Find partitions that have src/dst as masters
                std::vector<int> src_parts, dst_parts;
                for (int i = 0; i < num_partitions; ++i) {
                    auto it_src = partitions[i].find(src);
                    auto it_dst = partitions[i].find(dst);
                    
                    if (it_src != partitions[i].end() && it_src->second == 0) {
                        src_parts.push_back(i);
                    }
                    if (it_dst != partitions[i].end() && it_dst->second == 0) {
                        dst_parts.push_back(i);
                    }
                }
                
                for (int p : src_parts) {
                    if (!partitions_with_mirrors[p].count(dst)) {
                        partitions_with_mirrors[p][dst] = 1;
                        total_vertices[p]++;
                    }
                }
                for (int p : dst_parts) {
                    if (!partitions_with_mirrors[p].count(src)) {
                        partitions_with_mirrors[p][src] = 1;
                        total_vertices[p]++;
                    }
                }
            }
        }
        
        // Now count edges in each partition
        if (graph_info.use_streaming) {
            FILE* fin = fopen(filename, "rb");
            if (fin) {
                size_t edge_count = 0;
                size_t total_edges_to_process = graph_info.directed ? graph_info.edges : graph_info.edges * 2;
                
                while (edge_count < total_edges_to_process) {
                    VertexId src, dst;
                    if (fread(&src, sizeof(src), 1, fin) == 0) break;
                    if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                    
                    for (int i = 0; i < num_partitions; ++i) {
                        if (partitions_with_mirrors[i].count(src) && partitions_with_mirrors[i].count(dst)) {
                            total_edges[i]++;
                            bool src_master = (partitions_with_mirrors[i].at(src) == 0);
                            bool dst_master = (partitions_with_mirrors[i].at(dst) == 0);
                            if (!(src_master && dst_master)) {
                                replicated_edges[i]++;
                            }
                        }
                    }
                    edge_count++;
                }
                fclose(fin);
            }
        } else {
            for (const auto& edge : edges) {
                for (int i = 0; i < num_partitions; ++i) {
                    if (partitions_with_mirrors[i].count(edge.first) && partitions_with_mirrors[i].count(edge.second)) {
                        total_edges[i]++;
                        bool src_master = (partitions_with_mirrors[i].at(edge.first) == 0);
                        bool dst_master = (partitions_with_mirrors[i].at(edge.second) == 0);
                        if (!(src_master && dst_master)) {
                            replicated_edges[i]++;
                        }
                    }
                }
            }
        }
        
        // Save results
        saveEdgeCutResults(output_name, master_vertices, total_vertices, replicated_edges, total_edges, num_partitions);
    }
    
    // Vertex-Cut Partitioning (Random) - FIXED VERSION
void vertexCutPartitionRandom(const char* filename, int num_partitions, const std::string& output_name) {
    printf("  Vertex-Cut partitioning (%zu edges)...\n", graph_info.edges);
    
    std::vector<std::unordered_map<VertexId, int>> partitions(num_partitions);
    std::vector<int> edge_counts(num_partitions, 0);
    
    // Assign masters (balanced)
    std::unordered_map<VertexId, int> master_assignment;
    std::vector<VertexId> vertex_list(vertices.begin(), vertices.end());
    std::random_shuffle(vertex_list.begin(), vertex_list.end());
    
    for (size_t i = 0; i < vertex_list.size(); ++i) {
        master_assignment[vertex_list[i]] = i % num_partitions;
        // Initialize master vertices in their assigned partitions
        partitions[i % num_partitions][vertex_list[i]] = 0; // master
    }
    
    if (graph_info.use_streaming) {
        // Streaming approach
        FILE* fin = fopen(filename, "rb");
        if (!fin) return;
        
        size_t edge_count = 0;
        size_t total_edges_to_process = graph_info.directed ? graph_info.edges : graph_info.edges * 2;
        
        while (edge_count < total_edges_to_process) {
            VertexId src, dst;
            if (fread(&src, sizeof(src), 1, fin) == 0) break;
            if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
            
            // Randomly assign this edge to a partition
            int partition_id = rand() % num_partitions;
            
            // Add both vertices to the chosen partition
            // If vertex is not already in this partition, add it as a mirror
            if (!partitions[partition_id].count(src)) {
                partitions[partition_id][src] = (master_assignment[src] == partition_id) ? 0 : 1;
            }
            if (!partitions[partition_id].count(dst)) {
                partitions[partition_id][dst] = (master_assignment[dst] == partition_id) ? 0 : 1;
            }
            
            edge_counts[partition_id]++;
            edge_count++;

            if (!graph_info.directed) {
                VertexId src_copy, dst_copy;
                src_copy = dst;
                dst_copy = src;
                
                // Randomly assign this edge to a partition
                int partition_id = rand() % num_partitions;
                
                // Add both vertices to the chosen partition
                // If vertex is not already in this partition, add it as a mirror
                if (!partitions[partition_id].count(src_copy)) {
                    partitions[partition_id][src_copy] = (master_assignment[src_copy] == partition_id) ? 0 : 1;
                }
                if (!partitions[partition_id].count(dst_copy)) {
                    partitions[partition_id][dst_copy] = (master_assignment[dst_copy] == partition_id) ? 0 : 1;
                }
                
                edge_counts[partition_id]++;
                edge_count++;
            }
            
            if (edge_count % 5000000 == 0) {
                printf("    Processed %zu/%zu edges...\n", edge_count, total_edges_to_process);
            }
        }
        fclose(fin);
    } else {
        // In-memory approach
        for (const auto& edge : edges) {
            VertexId src = edge.first;
            VertexId dst = edge.second;
            
            // Randomly assign this edge to a partition
            int partition_id = rand() % num_partitions;
            
            // Add both vertices to the chosen partition
            // If vertex is not already in this partition, add it as a mirror
            if (!partitions[partition_id].count(src)) {
                partitions[partition_id][src] = (master_assignment[src] == partition_id) ? 0 : 1;
            }
            if (!partitions[partition_id].count(dst)) {
                partitions[partition_id][dst] = (master_assignment[dst] == partition_id) ? 0 : 1;
            }
            
            edge_counts[partition_id]++;
        }
    }
    
    // Save results
    saveVertexCutResults(partitions, edge_counts, output_name, num_partitions);
}

    void vertexCutPartitionGreedy(const char* filename, int num_partitions, const std::string& output_name) {
        printf("  Greedy Vertex-Cut partitioning (%zu edges)...\n", graph_info.edges);
        
        std::vector<std::unordered_map<VertexId, int>> partitions(num_partitions);
        
        // Assign masters (balanced)
        std::unordered_map<VertexId, int> master_assignment;
        std::vector<VertexId> vertex_list(vertices.begin(), vertices.end());
        std::random_shuffle(vertex_list.begin(), vertex_list.end());
        
        for (size_t i = 0; i < vertex_list.size(); ++i) {
            master_assignment[vertex_list[i]] = i % num_partitions;
        }
        
        // Track which partitions contain each vertex
        std::unordered_map<VertexId, std::unordered_set<int>> vertex_partitions;
        std::vector<int> edge_counts(num_partitions, 0);
        
        // Initialize with master partitions
        for (const auto& kv : master_assignment) {
            vertex_partitions[kv.first].insert(kv.second);
            partitions[kv.second][kv.first] = 0; // master
        }
        
        if (graph_info.use_streaming) {
            // Streaming greedy approach
            FILE* fin = fopen(filename, "rb");
            if (!fin) return;
            
            size_t edge_count = 0;
            size_t total_edges_to_process = graph_info.directed ? graph_info.edges : graph_info.edges * 2;
            
            while (edge_count < total_edges_to_process) {
                VertexId src, dst;
                if (fread(&src, sizeof(src), 1, fin) == 0) break;
                if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                
                // Find candidate partitions that already have src or dst
                std::vector<int> candidate_parts;
                for (int i = 0; i < num_partitions; ++i) {
                    if (vertex_partitions[src].count(i) || vertex_partitions[dst].count(i)) {
                        candidate_parts.push_back(i);
                    }
                }
                
                // If no candidates, choose partition with minimum edges
                if (candidate_parts.empty()) {
                    int min_edges = INT_MAX;
                    int best_part = 0;
                    for (int i = 0; i < num_partitions; ++i) {
                        if (edge_counts[i] < min_edges) {
                            min_edges = edge_counts[i];
                            best_part = i;
                        }
                    }
                    candidate_parts.push_back(best_part);
                }
                
                // Choose partition that minimizes replication cost
                int best_part = candidate_parts[0];
                int min_replication = INT_MAX;
                
                for (int part : candidate_parts) {
                    int replication_cost = 0;
                    if (!vertex_partitions[src].count(part)) replication_cost++;
                    if (!vertex_partitions[dst].count(part)) replication_cost++;
                    
                    if (replication_cost < min_replication || 
                       (replication_cost == min_replication && edge_counts[part] < edge_counts[best_part])) {
                        min_replication = replication_cost;
                        best_part = part;
                    }
                }
                
                // Assign edge to best partition
                partitions[best_part][src] = (master_assignment[src] == best_part) ? 0 : 1;
                partitions[best_part][dst] = (master_assignment[dst] == best_part) ? 0 : 1;
                vertex_partitions[src].insert(best_part);
                vertex_partitions[dst].insert(best_part);
                edge_counts[best_part]++;
                
                edge_count++;

                if (!graph_info.directed) {
                    VertexId src_copy, dst_copy;
                    src_copy = dst;
                    dst_copy = src;
                    
                    // Find candidate partitions that already have src or dst
                    std::vector<int> candidate_parts;
                    for (int i = 0; i < num_partitions; ++i) {
                        if (vertex_partitions[src_copy].count(i) || vertex_partitions[dst_copy].count(i)) {
                            candidate_parts.push_back(i);
                        }
                    }
                    
                    // If no candidates, choose partition with minimum edges
                    if (candidate_parts.empty()) {
                        int min_edges = INT_MAX;
                        int best_part = 0;
                        for (int i = 0; i < num_partitions; ++i) {
                            if (edge_counts[i] < min_edges) {
                                min_edges = edge_counts[i];
                                best_part = i;
                            }
                        }
                        candidate_parts.push_back(best_part);
                    }
                    
                    // Choose partition that minimizes replication cost
                    int best_part = candidate_parts[0];
                    int min_replication = INT_MAX;
                    
                    for (int part : candidate_parts) {
                        int replication_cost = 0;
                        if (!vertex_partitions[src_copy].count(part)) replication_cost++;
                        if (!vertex_partitions[dst_copy].count(part)) replication_cost++;
                        
                        if (replication_cost < min_replication || 
                        (replication_cost == min_replication && edge_counts[part] < edge_counts[best_part])) {
                            min_replication = replication_cost;
                            best_part = part;
                        }
                    }
                    
                    // Assign edge to best partition
                    partitions[best_part][src_copy] = (master_assignment[src_copy] == best_part) ? 0 : 1;
                    partitions[best_part][dst_copy] = (master_assignment[dst_copy] == best_part) ? 0 : 1;
                    vertex_partitions[src_copy].insert(best_part);
                    vertex_partitions[dst_copy].insert(best_part);
                    edge_counts[best_part]++;
                    
                    edge_count++;
                }
                if (edge_count % 5000000 == 0) {
                    printf("    Processed %zu/%zu edges...\n", edge_count, total_edges_to_process);
                }
            }
            fclose(fin);
        } else {
            // In-memory greedy approach
            // Process edges in random order for better load balancing
            std::vector<size_t> edge_indices(edges.size());
            for (size_t i = 0; i < edges.size(); i++) edge_indices[i] = i;
            std::random_shuffle(edge_indices.begin(), edge_indices.end());
            
            for (size_t idx : edge_indices) {
                const auto& edge = edges[idx];
                VertexId src = edge.first;
                VertexId dst = edge.second;
                
                // Find candidate partitions that already have src or dst
                std::vector<int> candidate_parts;
                for (int i = 0; i < num_partitions; ++i) {
                    if (vertex_partitions[src].count(i) || vertex_partitions[dst].count(i)) {
                        candidate_parts.push_back(i);
                    }
                }
                
                // If no candidates, choose partition with minimum edges
                if (candidate_parts.empty()) {
                    int min_edges = INT_MAX;
                    int best_part = 0;
                    for (int i = 0; i < num_partitions; ++i) {
                        if (edge_counts[i] < min_edges) {
                            min_edges = edge_counts[i];
                            best_part = i;
                        }
                    }
                    candidate_parts.push_back(best_part);
                }
                
                // Choose partition that minimizes replication cost
                int best_part = candidate_parts[0];
                int min_replication = INT_MAX;
                
                for (int part : candidate_parts) {
                    int replication_cost = 0;
                    if (!vertex_partitions[src].count(part)) replication_cost++;
                    if (!vertex_partitions[dst].count(part)) replication_cost++;
                    
                    if (replication_cost < min_replication || 
                       (replication_cost == min_replication && edge_counts[part] < edge_counts[best_part])) {
                        min_replication = replication_cost;
                        best_part = part;
                    }
                }
                
                // Assign edge to best partition
                partitions[best_part][src] = (master_assignment[src] == best_part) ? 0 : 1;
                partitions[best_part][dst] = (master_assignment[dst] == best_part) ? 0 : 1;
                vertex_partitions[src].insert(best_part);
                vertex_partitions[dst].insert(best_part);
                edge_counts[best_part]++;
            }
        }
        
        // Save results
        saveVertexCutResults(partitions, edge_counts, output_name, num_partitions);
        printf("  Greedy Vertex-Cut completed\n");
    }
    
    // Hybrid-Cut (PowerLyra)
    void hybridCutPartition(const char* filename, int num_partitions, const std::string& output_name) {
        printf("  Hybrid-Cut partitioning (%zu edges)...\n", graph_info.edges);
        
        std::vector<std::unordered_map<VertexId, int>> partitions(num_partitions);
        
        // Calculate degree threshold θ - using 90th percentile
        std::vector<int> degrees;
        for (const auto& kv : vertex_degree) {
            degrees.push_back(kv.second);
        }
        std::sort(degrees.begin(), degrees.end());
        int theta = degrees[std::min(degrees.size() - 1, (size_t)(degrees.size() * 0.9))]; // 90th percentile
        
        printf("  Hybrid-Cut threshold (theta): %d\n", theta);
        
        // Classify vertices as low-degree or high-degree
        std::unordered_set<VertexId> low_degree_vertices, high_degree_vertices;
        for (VertexId v : vertices) {
            if (vertex_degree[v] <= theta) {
                low_degree_vertices.insert(v);
            } else {
                high_degree_vertices.insert(v);
            }
        }
        
        printf("  Low-degree vertices: %zu, High-degree vertices: %zu\n", 
               low_degree_vertices.size(), high_degree_vertices.size());
        
        // Assign masters (balanced)
        std::unordered_map<VertexId, int> master_assignment;
        std::vector<VertexId> vertex_list(vertices.begin(), vertices.end());
        std::random_shuffle(vertex_list.begin(), vertex_list.end());
        
        for (size_t i = 0; i < vertex_list.size(); ++i) {
            master_assignment[vertex_list[i]] = i % num_partitions;
        }
        
        // Initialize all vertices as masters in their assigned partitions
        for (const auto& kv : master_assignment) {
            VertexId v = kv.first;
            int master_part = kv.second;
            partitions[master_part][v] = 0; // Mark as master
        }
        
        // Track edge counts
        std::vector<int> edge_counts(num_partitions, 0);
        
        if (graph_info.use_streaming) {
            // Streaming hybrid approach
            FILE* fin = fopen(filename, "rb");
            if (!fin) return;
            
            size_t edge_count = 0;
            size_t total_edges_to_process = graph_info.directed ? graph_info.edges : graph_info.edges * 2;
            
            while (edge_count < total_edges_to_process) {
                VertexId src, dst;
                if (fread(&src, sizeof(src), 1, fin) == 0) break;
                if (fread(&dst, sizeof(dst), 1, fin) == 0) break;
                
                bool src_low_degree = (low_degree_vertices.count(src) > 0);
                bool dst_low_degree = (low_degree_vertices.count(dst) > 0);
                
                int target_partition;
                
                if (src_low_degree && dst_low_degree) {
                    // Both low-degree: use edge-cut like approach (assign to src's master)
                    target_partition = master_assignment[src];
                } else if (!src_low_degree && dst_low_degree) {
                    // Source high-degree, destination low-degree: place with destination
                    target_partition = master_assignment[dst];
                } else if (src_low_degree && !dst_low_degree) {
                    // Source low-degree, destination high-degree: place with source
                    target_partition = master_assignment[src];
                } else {
                    // Both high-degree: use load-balanced vertex-cut
                    int min_edges = INT_MAX;
                    int best_part = 0;
                    for (int i = 0; i < num_partitions; ++i) {
                        if (edge_counts[i] < min_edges) {
                            min_edges = edge_counts[i];
                            best_part = i;
                        }
                    }
                    target_partition = best_part;
                }
                
                // Add vertices to target partition (as mirrors if not masters)
                partitions[target_partition][src] = (master_assignment[src] == target_partition) ? 0 : 1;
                partitions[target_partition][dst] = (master_assignment[dst] == target_partition) ? 0 : 1;
                edge_counts[target_partition]++;
                
                edge_count++;

                if (!graph_info.directed) {
                    VertexId src_copy, dst_copy;
                    src_copy = dst;
                    dst_copy = src;
                    
                    
                    bool src_low_degree = (low_degree_vertices.count(src_copy) > 0);
                    bool dst_low_degree = (low_degree_vertices.count(dst_copy) > 0);
                    
                    int target_partition;
                    
                    if (src_low_degree && dst_low_degree) {
                        // Both low-degree: use edge-cut like approach (assign to src's master)
                        target_partition = master_assignment[src_copy];
                    } else if (!src_low_degree && dst_low_degree) {
                        // Source high-degree, destination low-degree: place with destination
                        target_partition = master_assignment[dst_copy];
                    } else if (src_low_degree && !dst_low_degree) {
                        // Source low-degree, destination high-degree: place with source
                        target_partition = master_assignment[src_copy];
                    } else {
                        // Both high-degree: use load-balanced vertex-cut
                        int min_edges = INT_MAX;
                        int best_part = 0;
                        for (int i = 0; i < num_partitions; ++i) {
                            if (edge_counts[i] < min_edges) {
                                min_edges = edge_counts[i];
                                best_part = i;
                            }
                        }
                        target_partition = best_part;
                    }
                    
                    // Add vertices to target partition (as mirrors if not masters)
                    partitions[target_partition][src_copy] = (master_assignment[src_copy] == target_partition) ? 0 : 1;
                    partitions[target_partition][dst_copy] = (master_assignment[dst_copy] == target_partition) ? 0 : 1;
                    edge_counts[target_partition]++;
                    
                    edge_count++;
                }

                if (edge_count % 5000000 == 0) {
                    printf("    Processed %zu/%zu edges...\n", edge_count, total_edges_to_process);
                }
            }
            fclose(fin);
        } else {
            // In-memory hybrid approach
            for (const auto& edge : edges) {
                VertexId src = edge.first;
                VertexId dst = edge.second;
                
                bool src_low_degree = (low_degree_vertices.count(src) > 0);
                bool dst_low_degree = (low_degree_vertices.count(dst) > 0);
                
                int target_partition;
                
                if (src_low_degree && dst_low_degree) {
                    // Both low-degree: use edge-cut like approach
                    target_partition = master_assignment[src];
                } else if (!src_low_degree && dst_low_degree) {
                    // Source high-degree, destination low-degree: place with destination
                    target_partition = master_assignment[dst];
                } else if (src_low_degree && !dst_low_degree) {
                    // Source low-degree, destination high-degree: place with source
                    target_partition = master_assignment[src];
                } else {
                    // Both high-degree: use load-balanced vertex-cut
                    int min_edges = INT_MAX;
                    int best_part = 0;
                    for (int i = 0; i < num_partitions; ++i) {
                        if (edge_counts[i] < min_edges) {
                            min_edges = edge_counts[i];
                            best_part = i;
                        }
                    }
                    target_partition = best_part;
                }
                
                // Add vertices to target partition (as mirrors if not masters)
                partitions[target_partition][src] = (master_assignment[src] == target_partition) ? 0 : 1;
                partitions[target_partition][dst] = (master_assignment[dst] == target_partition) ? 0 : 1;
                edge_counts[target_partition]++;
            }
        }
        
        // Save results
        saveVertexCutResults(partitions, edge_counts, output_name, num_partitions);
        printf("  Hybrid-Cut completed\n");
    }
    
    void saveEdgeCutResults(const std::string& filename,
                          const std::vector<int>& master_vertices,
                          const std::vector<int>& total_vertices,
                          const std::vector<int>& replicated_edges,
                          const std::vector<int>& total_edges,
                          int num_partitions) {
        std::ofstream fout(filename.c_str());
        
        for (int i = 0; i < num_partitions; ++i) {
            fout << "Partition " << i << std::endl;
            fout << master_vertices[i] << std::endl;
            fout << total_vertices[i] << std::endl;
            fout << replicated_edges[i] << std::endl;
            fout << total_edges[i] << std::endl;
        }
        
        fout.close();
        printf("  Edge-Cut results saved: %s\n", filename.c_str());
    }
    
    void saveVertexCutResults(const std::vector<std::unordered_map<VertexId, int>>& partitions,
                            const std::vector<int>& edge_counts,
                            const std::string& filename, int num_partitions) {
        std::ofstream fout(filename.c_str());
        
        for (int i = 0; i < num_partitions; ++i) {
            const auto& partition = partitions[i];
            int master_vertices = 0;
            
            for (const auto& kv : partition) {
                if (kv.second == 0) master_vertices++;
            }
            
            fout << "Partition " << i << std::endl;
            fout << master_vertices << std::endl;
            fout << partition.size() << std::endl;
            fout << edge_counts[i] << std::endl;
        }
        
        fout.close();
        printf("  Vertex-Cut results saved: %s\n", filename.c_str());
    }
    
    void runExperiments(const char* filename, const GraphInfo& info) {
        if (!readBinaryGraph(filename, info)) {
            return;
        }
        
        int partition_counts[] = {2, 3, 4, 8};
        
        for (int n : partition_counts) {
            printf("\n=== %s with %d partitions ===\n", info.name.c_str(), n);
            
            // Edge-Cut
            printf("--- Edge-Cut ---\n");
            auto edge_cut = edgeCutPartition(n);
            std::string edgecut_file = info.name + "_edgecut_" + std::to_string(n) + ".txt";
            computeEdgeCutStatistics(edge_cut, filename, n, edgecut_file);
            
            // Vertex-Cut
            printf("--- Vertex-Cut ---\n");
            std::string vertexcut_file = info.name + "_vertexcut_random_" + std::to_string(n) + ".txt";
            vertexCutPartitionRandom(filename, n, vertexcut_file);

            printf("--- Vertex-Cut (Greedy) ---\n");
            std::string vertexcut_greedy_file = info.name + "_vertexcut_greedy_" + std::to_string(n) + ".txt";
            vertexCutPartitionGreedy(filename, n, vertexcut_greedy_file);
            
            printf("--- Hybrid-Cut (PowerLyra) ---\n");
            std::string hybridcut_file = info.name + "_hybridcut_" + std::to_string(n) + ".txt";
            hybridCutPartition(filename, n, hybridcut_file);
        }
    }
};

// Graph database with optimized settings
std::unordered_map<std::string, GraphInfo> graph_database = {
    {"small-5", {"small-5", 5, 5, false, false}},
    {"roadNet-PA", {"roadNet-PA", 1088092, 3083796, true, true}},
    {"synthesized-1b", {"synthesized-1b", 1000000, 4780364, false, true}},
    {"twitter-2010", {"twitter-2010", 41652230, 1468365182, true, true}}
};

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s [graph_file] [graph_name]\n", argv[0]);
        fprintf(stderr, "Available graphs:\n");
        for (const auto& kv : graph_database) {
            fprintf(stderr, "  %s\n", kv.first.c_str());
        }
        fprintf(stderr, "Example: %s small-5.graph small-5\n", argv[0]);
        exit(-1);
    }
    
    std::string graph_name = argv[2];
    auto it = graph_database.find(graph_name);
    if (it == graph_database.end()) {
        fprintf(stderr, "Unknown graph: %s\n", graph_name.c_str());
        fprintf(stderr, "Available: small-5, roadNet-PA, synthesized-1b, twitter-2010\n");
        exit(-1);
    }
    
    // Set random seed for reproducibility
    srand(42);
    
    GraphPartitioner partitioner;
    
    if (graph_name == "twitter-2010") {
        printf("WARNING: Twitter graph will take a long time (hours)!\n");
    }
    
    partitioner.runExperiments(argv[1], it->second);
    
    return 0;
}