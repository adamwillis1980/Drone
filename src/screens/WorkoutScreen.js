import React, { useState, useEffect, useRef, useCallback } from 'react';
import {
  View, Text, ScrollView, TextInput, TouchableOpacity,
  StyleSheet, Alert, KeyboardAvoidingView, Platform,
  Keyboard,
} from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { loadSessions, saveSessions, getLastSession } from '../storage';
import { colors } from '../theme';

export default function WorkoutScreen({ navigation, route }) {
  const { day, duration } = route.params;
  const [exercises, setExercises] = useState([]);
  const isCompleting = useRef(false);

  // Build initial exercise state with last-session prepopulation
  useEffect(() => {
    async function init() {
      const sessions    = await loadSessions();
      const lastSession = getLastSession(sessions, day.id, duration);
      const exList = (day[duration] || []).map((ex, exIdx) => {
        const lastEx = lastSession?.exercises?.[exIdx];
        return {
          exercise: ex.exercise,
          notes:    ex.notes || '',
          unit:     ex.unit || 'kg',
          sets: Array.from({ length: ex.sets }, (_, setIdx) => {
            const lastSet = lastEx?.sets?.[setIdx];
            return {
              reps:      String(lastSet?.reps      ?? ex.targetReps),
              weight:    String(lastSet?.weight    ?? ex.targetWeight),
              completed: false,
            };
          }),
        };
      });
      setExercises(exList);
    }
    init();
  }, []);

  // Update header with live progress
  useEffect(() => {
    const total = exercises.reduce((n, ex) => n + ex.sets.length, 0);
    const done  = exercises.reduce((n, ex) => n + ex.sets.filter(s => s.completed).length, 0);
    navigation.setOptions({
      title: total ? `${duration} · ${done}/${total} sets` : duration,
    });
  }, [exercises, duration, navigation]);

  // Confirm before leaving via back gesture / button
  useEffect(() => {
    const unsub = navigation.addListener('beforeRemove', e => {
      if (isCompleting.current) return;
      e.preventDefault();
      Alert.alert(
        'Leave Workout?',
        'Your progress will be lost.',
        [
          { text: 'Stay',  style: 'cancel' },
          { text: 'Leave', style: 'destructive', onPress: () => navigation.dispatch(e.data.action) },
        ]
      );
    });
    return unsub;
  }, [navigation]);

  function updateSet(exIdx, setIdx, field, value) {
    setExercises(prev => prev.map((ex, ei) =>
      ei !== exIdx ? ex : {
        ...ex,
        sets: ex.sets.map((set, si) =>
          si !== setIdx ? set : { ...set, [field]: value }
        ),
      }
    ));
  }

  function toggleSet(exIdx, setIdx) {
    Keyboard.dismiss();
    setExercises(prev => prev.map((ex, ei) =>
      ei !== exIdx ? ex : {
        ...ex,
        sets: ex.sets.map((set, si) =>
          si !== setIdx ? set : { ...set, completed: !set.completed }
        ),
      }
    ));
  }

  async function handleComplete() {
    isCompleting.current = true;
    const session = {
      id:        `session_${Date.now()}`,
      planId:    day.id,
      dayId:     day.id,
      dayName:   day.name,
      duration,
      timestamp: Date.now(),
      exercises: exercises.map(ex => ({
        exercise: ex.exercise,
        unit:     ex.unit,
        sets:     ex.sets.map(s => ({
          reps:      parseInt(s.reps)    || 0,
          weight:    parseFloat(s.weight) || 0,
          completed: s.completed,
        })),
      })),
    };
    const existing = await loadSessions();
    await saveSessions([...existing, session]);
    navigation.replace('Complete', { session });
  }

  if (!exercises.length) {
    return <View style={s.loading}><Text style={{ color: colors.muted }}>Loading workout…</Text></View>;
  }

  return (
    <KeyboardAvoidingView
      style={{ flex: 1 }}
      behavior={Platform.OS === 'ios' ? 'padding' : 'height'}
    >
      <SafeAreaView style={s.container} edges={['bottom']}>
        <ScrollView
          contentContainerStyle={s.content}
          keyboardShouldPersistTaps="handled"
        >
          {exercises.map((ex, exIdx) => {
            const isBW    = ex.unit === 'bw';
            const allDone = ex.sets.every(s => s.completed);
            return (
              <View
                key={exIdx}
                style={[s.exCard, allDone && s.exCardDone]}
              >
                <View style={s.exHeader}>
                  <Text style={s.exName}>{ex.exercise}</Text>
                  {!!ex.notes && <Text style={s.exNotes}>{ex.notes}</Text>}
                  {isBW && (
                    <View style={s.bwTag}>
                      <Text style={s.bwTagText}>Bodyweight</Text>
                    </View>
                  )}
                </View>

                {ex.sets.map((set, setIdx) => (
                  <View
                    key={setIdx}
                    style={[
                      s.setRow,
                      set.completed && s.setRowDone,
                      setIdx === ex.sets.length - 1 && { borderBottomWidth: 0 },
                    ]}
                  >
                    <Text style={s.setNum}>Set {setIdx + 1}</Text>

                    <View style={s.setInputs}>
                      {!isBW && (
                        <View style={s.setField}>
                          <Text style={s.setLabel}>kg</Text>
                          <TextInput
                            style={[s.setInput, set.completed && s.setInputDone]}
                            value={set.weight}
                            onChangeText={v => updateSet(exIdx, setIdx, 'weight', v)}
                            keyboardType="decimal-pad"
                            returnKeyType="done"
                            editable={!set.completed}
                            selectTextOnFocus
                          />
                        </View>
                      )}
                      <View style={s.setField}>
                        <Text style={s.setLabel}>reps</Text>
                        <TextInput
                          style={[s.setInput, set.completed && s.setInputDone]}
                          value={set.reps}
                          onChangeText={v => updateSet(exIdx, setIdx, 'reps', v)}
                          keyboardType="number-pad"
                          returnKeyType="done"
                          editable={!set.completed}
                          selectTextOnFocus
                        />
                      </View>
                    </View>

                    <TouchableOpacity
                      style={[s.doneBtn, set.completed && s.doneBtnDone]}
                      onPress={() => toggleSet(exIdx, setIdx)}
                      hitSlop={{ top: 8, bottom: 8, left: 8, right: 8 }}
                    >
                      <Text style={[s.doneBtnText, set.completed && s.doneBtnTextDone]}>
                        {set.completed ? '✓' : '○'}
                      </Text>
                    </TouchableOpacity>
                  </View>
                ))}
              </View>
            );
          })}

          <TouchableOpacity style={s.finishBtn} onPress={handleComplete} activeOpacity={0.8}>
            <Text style={s.finishBtnText}>Complete Workout</Text>
          </TouchableOpacity>
        </ScrollView>
      </SafeAreaView>
    </KeyboardAvoidingView>
  );
}

const s = StyleSheet.create({
  loading:     { flex: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: colors.bg },
  container:   { flex: 1, backgroundColor: colors.bg },
  content:     { padding: 16, paddingBottom: 40 },
  exCard: {
    backgroundColor: colors.card,
    borderRadius: 12,
    marginBottom: 14,
    overflow: 'hidden',
    borderWidth: 2,
    borderColor: 'transparent',
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  exCardDone:   { borderColor: colors.success },
  exHeader:     { padding: 14, paddingBottom: 12, borderBottomWidth: 1, borderBottomColor: colors.border },
  exName:       { fontSize: 16, fontWeight: '700', color: colors.text },
  exNotes:      { fontSize: 12, color: colors.muted, marginTop: 3 },
  bwTag:        { alignSelf: 'flex-start', backgroundColor: colors.primaryLight, borderRadius: 20, paddingHorizontal: 8, paddingVertical: 2, marginTop: 5 },
  bwTagText:    { fontSize: 11, fontWeight: '600', color: colors.primary },
  setRow:       { flexDirection: 'row', alignItems: 'center', padding: 12, paddingHorizontal: 14, borderBottomWidth: 1, borderBottomColor: colors.border },
  setRowDone:   { backgroundColor: colors.successLight },
  setNum:       { width: 44, fontSize: 13, fontWeight: '600', color: colors.muted },
  setInputs:    { flex: 1, flexDirection: 'row', gap: 10 },
  setField:     { flex: 1 },
  setLabel:     { fontSize: 10, fontWeight: '700', color: colors.muted, textTransform: 'uppercase', letterSpacing: 0.4, marginBottom: 4 },
  setInput: {
    borderWidth: 1.5,
    borderColor: colors.border,
    borderRadius: 8,
    padding: 8,
    fontSize: 17,
    fontWeight: '700',
    textAlign: 'center',
    color: colors.text,
    backgroundColor: colors.bg,
  },
  setInputDone: { borderColor: 'transparent', backgroundColor: 'transparent', color: colors.success },
  doneBtn:      { width: 44, height: 44, borderRadius: 22, borderWidth: 2, borderColor: colors.border, backgroundColor: colors.card, alignItems: 'center', justifyContent: 'center', marginLeft: 10 },
  doneBtnDone:  { backgroundColor: colors.success, borderColor: colors.success },
  doneBtnText:  { fontSize: 20, color: colors.muted },
  doneBtnTextDone: { color: '#fff' },
  finishBtn:    { backgroundColor: colors.success, borderRadius: 12, padding: 16, alignItems: 'center', marginTop: 8 },
  finishBtnText: { fontSize: 17, fontWeight: '700', color: '#fff' },
});
