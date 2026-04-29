import React, { useState, useCallback } from 'react';
import {
  View, Text, FlatList, TouchableOpacity, StyleSheet,
} from 'react-native';
import { useFocusEffect } from '@react-navigation/native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { loadSessions } from '../storage';
import { colors } from '../theme';

export default function HistoryScreen() {
  const [sessions, setSessions] = useState([]);
  const [openId, setOpenId]     = useState(null);

  useFocusEffect(
    useCallback(() => {
      let active = true;
      loadSessions().then(s => {
        if (active) setSessions([...s].sort((a, b) => b.timestamp - a.timestamp));
      });
      return () => { active = false; };
    }, [])
  );

  if (!sessions.length) {
    return (
      <SafeAreaView style={s.container} edges={['bottom']}>
        <View style={s.empty}>
          <Text style={s.emptyIcon}>📋</Text>
          <Text style={s.emptyText}>No workouts yet.{'\n'}Start your first one from Home!</Text>
        </View>
      </SafeAreaView>
    );
  }

  function renderSession({ item: session }) {
    const isOpen = openId === session.id;
    const totalSets = session.exercises.reduce((n, ex) => n + ex.sets.length, 0);
    const doneSets  = session.exercises.reduce((n, ex) => n + ex.sets.filter(x => x.completed).length, 0);
    const d = new Date(session.timestamp);
    const dateStr = d.toLocaleDateString('en-GB', { weekday: 'short', day: 'numeric', month: 'short' });
    const timeStr = d.toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });

    return (
      <TouchableOpacity
        style={s.card}
        onPress={() => setOpenId(isOpen ? null : session.id)}
        activeOpacity={0.8}
      >
        <View style={s.cardTop}>
          <View style={{ flex: 1 }}>
            <Text style={s.sessionName}>{session.dayName}</Text>
            <Text style={s.sessionDate}>{dateStr} at {timeStr}</Text>
          </View>
          <View style={s.badge}>
            <Text style={s.badgeText}>{session.duration}</Text>
          </View>
        </View>
        <Text style={s.meta}>{doneSets}/{totalSets} sets · {session.exercises.length} exercises</Text>

        {isOpen && (
          <View style={s.detail}>
            {session.exercises.map((ex, i) => {
              const setStr = ex.sets.map(set => {
                const w = ex.unit === 'bw' ? 'BW' : `${set.weight}kg`;
                return `${w}×${set.reps}`;
              }).join('  ');
              return (
                <View key={i} style={[s.exRow, i === session.exercises.length - 1 && { borderBottomWidth: 0 }]}>
                  <Text style={s.exName}>{ex.exercise}</Text>
                  <Text style={s.exSets}>{setStr}</Text>
                </View>
              );
            })}
          </View>
        )}
      </TouchableOpacity>
    );
  }

  return (
    <SafeAreaView style={s.container} edges={['bottom']}>
      <FlatList
        data={sessions}
        keyExtractor={s => s.id}
        renderItem={renderSession}
        contentContainerStyle={{ padding: 16, paddingBottom: 32 }}
      />
    </SafeAreaView>
  );
}

const s = StyleSheet.create({
  container: { flex: 1, backgroundColor: colors.bg },
  empty:     { flex: 1, alignItems: 'center', justifyContent: 'center', padding: 40 },
  emptyIcon: { fontSize: 48, marginBottom: 12 },
  emptyText: { fontSize: 15, color: colors.muted, textAlign: 'center', lineHeight: 22 },
  card: {
    backgroundColor: colors.card,
    borderRadius: 12,
    padding: 16,
    marginBottom: 10,
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  cardTop:     { flexDirection: 'row', alignItems: 'flex-start', marginBottom: 6 },
  sessionName: { fontSize: 15, fontWeight: '600', color: colors.text, marginBottom: 2 },
  sessionDate: { fontSize: 12, color: colors.muted },
  badge:       { backgroundColor: colors.primaryLight, borderRadius: 20, paddingHorizontal: 10, paddingVertical: 3, marginLeft: 8 },
  badgeText:   { fontSize: 11, fontWeight: '700', color: colors.primary },
  meta:        { fontSize: 12, color: colors.muted },
  detail:      { marginTop: 12, borderTopWidth: 1, borderTopColor: colors.border, paddingTop: 8 },
  exRow:       { paddingVertical: 6, borderBottomWidth: 1, borderBottomColor: colors.border },
  exName:      { fontSize: 13, fontWeight: '600', color: colors.text, marginBottom: 2 },
  exSets:      { fontSize: 12, color: colors.muted },
});
