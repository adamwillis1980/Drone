import React from 'react';
import { NavigationContainer } from '@react-navigation/native';
import { createBottomTabNavigator } from '@react-navigation/bottom-tabs';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { SafeAreaProvider } from 'react-native-safe-area-context';
import { Text } from 'react-native';

import HomeScreen    from './src/screens/HomeScreen';
import DaySelectScreen from './src/screens/DaySelectScreen';
import WorkoutScreen from './src/screens/WorkoutScreen';
import CompleteScreen from './src/screens/CompleteScreen';
import HistoryScreen from './src/screens/HistoryScreen';
import PlansScreen   from './src/screens/PlansScreen';
import { colors }   from './src/theme';

const Tab   = createBottomTabNavigator();
const Stack = createNativeStackNavigator();

function HomeStack() {
  return (
    <Stack.Navigator
      screenOptions={{
        headerStyle:      { backgroundColor: colors.primary },
        headerTintColor:  '#fff',
        headerTitleStyle: { fontWeight: '700' },
      }}
    >
      <Stack.Screen name="HomeScreen" component={HomeScreen} options={{ headerShown: false }} />
      <Stack.Screen name="DaySelect"  component={DaySelectScreen} options={({ route }) => ({ title: route.params.day.name })} />
      <Stack.Screen name="Workout"    component={WorkoutScreen}   options={{ gestureEnabled: false }} />
      <Stack.Screen name="Complete"   component={CompleteScreen}  options={{ headerShown: false, gestureEnabled: false }} />
    </Stack.Navigator>
  );
}

function TabIcon({ emoji, focused }) {
  return <Text style={{ fontSize: 22, opacity: focused ? 1 : 0.5 }}>{emoji}</Text>;
}

export default function App() {
  return (
    <SafeAreaProvider>
      <NavigationContainer>
        <Tab.Navigator
          screenOptions={{
            tabBarActiveTintColor:   colors.primary,
            tabBarInactiveTintColor: colors.muted,
            tabBarStyle:             { borderTopColor: '#e2e8f0' },
            headerStyle:             { backgroundColor: colors.primary },
            headerTintColor:         '#fff',
            headerTitleStyle:        { fontWeight: '700' },
          }}
        >
          <Tab.Screen
            name="HomeTab"
            component={HomeStack}
            options={{
              headerShown: false,
              title: 'Home',
              tabBarIcon: ({ focused }) => <TabIcon emoji="🏠" focused={focused} />,
            }}
          />
          <Tab.Screen
            name="History"
            component={HistoryScreen}
            options={{
              title: 'History',
              tabBarIcon: ({ focused }) => <TabIcon emoji="📋" focused={focused} />,
            }}
          />
          <Tab.Screen
            name="Plans"
            component={PlansScreen}
            options={{
              title: 'Plans',
              tabBarIcon: ({ focused }) => <TabIcon emoji="📝" focused={focused} />,
            }}
          />
        </Tab.Navigator>
      </NavigationContainer>
    </SafeAreaProvider>
  );
}
