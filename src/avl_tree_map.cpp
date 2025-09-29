//
// Created by User on 17.09.2025.
//

#include "avl_tree_map.h"

// Api realization
[[maybe_unused]] bool AvlTreeMap::insert(int key, std::string &val) {
    bool inserted = false;
    root = insert(root, key, val, inserted);
    return inserted;
}

bool AvlTreeMap::find(int key, std::string &out) {
    const node* p = root;
    while (p) {
        if (key < p->key) {
            p = p->left;
        } else if (key > p->key) {
            p = p->right;
        } else {
            out = p->val;
            return true;
        }
    }
    return false;
}

[[maybe_unused]] bool AvlTreeMap::remove(int key) {
    bool removed = false;
    root = remove(root, key, removed);
    return removed;
}

// Node realization
unsigned char AvlTreeMap::height(node *p) {
    return p ? p->height : 0;
}

int AvlTreeMap::bfactor(node *p) {
    return height(p->right) - height(p->left);
}

void AvlTreeMap::fixHeight(node *p) {
    unsigned char hl = height(p->left);
    unsigned char hr = height(p->right);
    p->height = (hl > hr ? hl : hr) + 1;
}

AvlTreeMap::node *AvlTreeMap::rotateRight(node *p) {
    node *q = p->left;
    p->left = q->right;
    q->right = p;
    fixHeight(p);
    fixHeight(q);
    return q;
}

AvlTreeMap::node *AvlTreeMap::rotateLeft(node *q) {
    node *p = q->right;
    q->right = p->left;
    p->left = q;
    fixHeight(q);
    fixHeight(p);
    return p;
}

AvlTreeMap::node *AvlTreeMap::balance(node *p) {
    fixHeight(p);
    if (bfactor(p) == 2) {
        if (bfactor(p->right) < 0)
            p->right = rotateRight(p->right);
        return rotateLeft(p);
    }
    if (bfactor(p) == -2) {
        if (bfactor(p->left) > 0)
            p->left = rotateLeft(p->left);
        return rotateRight(p);
    }
    return p;
}

AvlTreeMap::node *AvlTreeMap::insert(node *p, int k, std::string &v, bool &inserted) {
    if (!p) {
        inserted = true;
        return new node(k, v);
    }
    if (k < p->key)
        p->left = insert(p->left, k, v, inserted);
    else if (k > p->key)
        p->right = insert(p->right, k, v, inserted);
    return balance(p);
}

AvlTreeMap::node *AvlTreeMap::findMin(node *p) {
    return p->left ? findMin(p->left) : p;
}

AvlTreeMap::node *AvlTreeMap::removeMin(node *p) {
    if (p->left == nullptr)
        return p->right;
    p->left = removeMin(p->left);
    return balance(p);
}

AvlTreeMap::node *AvlTreeMap::remove(node *p, int k, bool &removed) {
    if (!p) return nullptr;
    if (k < p->key)
        p->left = remove(p->left, k, removed);
    else if (k > p->key)
        p->right = remove(p->right, k, removed);
    else //  k == p->key
    {
        node *q = p->left;
        node *r = p->right;
        delete p;
        removed = true;
        if (!r) return q;
        node *min = findMin(r);
        min->right = removeMin(r);
        min->left = q;
        return balance(min);
    }
    return balance(p);
}


void AvlTreeMap::print(std::ostream &os) const {
    if (!root) {
        os << "<empty>\n";
        return;
    }
    printSubtree(root, "", true, 'N', os); // 'N' — корень
}

void AvlTreeMap::printSubtree(const AvlTreeMap::node *p,
                              const std::string &prefix,
                              bool isTail,
                              char side,
                              std::ostream &os) {
    if (!p) return;

    std::string edge;
    switch (side) {
        case 'L':
            edge = "/-- ";
            break;   // левый ребёнок
        case 'R':
            edge = "\\-- ";
            break;  // правый ребёнок
        default:
            edge = "-- ";
            break;   // корень
    }

    os << prefix << edge
       << '[' << p->key << "] \"" << p->val << "\""
       << " (h=" << static_cast<int>(p->height) << ")\n";

    const std::string childPrefix = prefix + (isTail ? "    " : "|   ");

    const bool hasLeft = (p->left != nullptr);
    const bool hasRight = (p->right != nullptr);
    if (!hasLeft && !hasRight) return;

    if (hasLeft && hasRight) {
        // левый — не последний, правый — последний
        printSubtree(p->left, childPrefix, false, 'L', os);
        printSubtree(p->right, childPrefix, true, 'R', os);
    } else if (hasLeft) {
        printSubtree(p->left, childPrefix, true, 'L', os);
    } else { // hasRight
        printSubtree(p->right, childPrefix, true, 'R', os);
    }
}

void AvlTreeMap::printInorder(std::ostream &os) const {
    if (!root) {
        os << "<empty>\n";
        return;
    }
    inorder(root, os);
    os << '\n';
}

void AvlTreeMap::inorder(const AvlTreeMap::node *p, std::ostream &os) {
    if (!p) return;
    inorder(p->left, os);
    os << p->key << ":\"" << p->val << "\" ";
    inorder(p->right, os);
}
