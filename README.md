# Graph Partitioning 

This repository contains my implementation of **graph partitioning algorithms** for the **Introduction to Big Data Systems** course at **Tsinghua University**.  
The assignment covers **edge-cut**, **vertex-cut (random & greedy)**, and **hybrid-cut** strategies for partitioning graphs.


## Overview

Graph partitioning is a key technique in distributed graph processing systems.  
The goal is to **reduce inter-partition communication** and **ensure load balance** across multiple machines.  

This assignment implements traditional strategies:

1. **Edge-Cut** — Assign vertices to partitions, cut edges across partitions.  
2. **Vertex-Cut** — Assign edges to partitions, cut vertices across partitions.  
3. **Hybrid-Cut** — PowerLyra approach, adapts based on vertex degree.

---

## Background

### Balanced P-way Edge-Cut

- Vertices are evenly assigned to `p` machines.  
- Minimize the number of edges spanning multiple partitions.  
- Creates **mirror vertices** for edges crossing partitions.  

### Balanced P-way Vertex-Cut

- Edges are evenly assigned to `p` machines.  
- Minimize the number of vertices replicated across partitions.  
- Each vertex has a **master** replica and several **mirrors**.  
- Edge assignment can be **random** or **greedy (coordinated)**.

### Balanced P-way Hybrid-Cut

- Differentiates low-degree and high-degree vertices.  
- Combines edge-cut and vertex-cut adaptively.  
- Detailed description in **Chapter 4.1 of PowerLyra’s Paper**.

---

## Assignment Requirements

Given:

- Graph dataset in binary form.  
- Number of partitions `N`.  

You are required to:

- Partition the input graph into `N` parts.  
- Output **basic partition information** including vertex masters, mirrors, and edge assignments.  

Graph types:

- Directed or undirected (treat undirected as two directed edges).


## Partitioning Methods

### Edge-Cut Partitioning

**Core Idea:** Keep each vertex entirely in one partition, cut edges across partitions.

**Implementation:**

- Randomly shuffle vertices and assign in round-robin.  
- Each vertex stored as a **master** in exactly one partition.  
- Edges crossing partitions create **mirrors** and **replications**.

**Characteristics:**

- Unique vertex assignment per partition.  
- Edges may be replicated.  
- Performs well for **low-degree vertices**.

---

### Vertex-Cut Partitioning (Random)

**Core Idea:** Assign edges randomly to partitions.

**Implementation:**

- Each vertex has a **master partition**.  
- Randomly assign edges to partitions.  
- Vertices appear in all partitions containing incident edges.

**Characteristics:**

- Edges uniquely assigned.  
- Vertices may be highly replicated.  
- Simple but may increase replication factor.

---

### Vertex-Cut Partitioning (Greedy)

**Core Idea:** Minimize vertex replication using a greedy strategy.

**Implementation:**

- Prefer partitions that already contain one endpoint.  
- Choose partition minimizing new vertex replication.  
- Break ties using partition with fewer edges.  

**Characteristics:**

- Lower replication than random vertex-cut.  
- Good balance between replication and load.  
- More computationally expensive.

---

### Hybrid-Cut (PowerLyra)

**Core Idea:** Combine edge-cut and vertex-cut based on vertex degree.

**Implementation:**

- Classify vertices as **high-degree** or **low-degree**.  
- Strategy:
  - Low-Low: edge-cut  
  - High-Low or Low-High: assign to low-degree vertex partition  
  - High-High: vertex-cut with load balancing

**Characteristics:**

- Edge-cut for low-degree regions.  
- Vertex-cut for high-degree hubs.  
- Automatically adapts to graph structure.

---

## Graph Characteristics

| Graph            | Vertices | Edges     | Type                  | Characteristics                     |
|-----------------|----------|-----------|----------------------|------------------------------------|
| Small-5          | 5        | 5         | Tiny, dense           | Algorithms perform similarly       |
| RoadNet-PA       | ~1M      | ~3M       | Road network, planar  | Low avg degree, geographical locality |
| Synthesized-1B   | 1M       | ~4.8M     | Synthetic, undirected | Moderate degree, controlled structure |
| Twitter-2010     | ~42M     | ~1.5B     | Scale-free, social    | Power-law degree, high-degree hubs |

---

## Performance Analysis
- This results are put in the folder "results"

## How to Compile and Run

**Compile:**

```bash
g++ -std=c++11 -O3 file_name.cpp -o file_name


